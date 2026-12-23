/*
 * settings_store.cpp
 *
 * Keeps the settings of the user in flash memory, when the power is off.
 *
 * Flash can only be erased per sector (4 kB), and this wears it out: a sector
 * lasts about 100,000 times. It can be written per page (256 bytes). So each
 * page of the last two sectors is a slot for one record, and records are written
 * one after the other. The valid record with the highest sequence number is the
 * latest.
 *
 * A sector is erased when its first slot is needed again. The latest record is
 * then in the other sector, so there is always a valid one if the power fails.
 */
#include "settings_store.h"

#include <stddef.h>
#include <string.h>

#include "hardware/flash.h"
#include "pico/flash.h"

namespace usdr {
namespace {

constexpr uint32_t kMagic = 0x52445375;  // "uSDR"
constexpr uint32_t kVersion = 1;

struct Record {
  uint32_t magic;
  uint32_t version;
  uint32_t sequence;
  Settings settings;
  uint32_t checksum;  // Of everything above
};

constexpr int kNumSectors = 2;
constexpr int kSlotsPerSector = FLASH_SECTOR_SIZE / FLASH_PAGE_SIZE;
constexpr int kNumSlots = kNumSectors * kSlotsPerSector;
// The end of the flash, far away from the program at the start
constexpr uint32_t kFlashOffset =
    PICO_FLASH_SIZE_BYTES - kNumSectors * FLASH_SECTOR_SIZE;

constexpr uint32_t kTimeoutMs = 100;  // For stopping the other core

static_assert(sizeof(Record) <= FLASH_PAGE_SIZE, "Record must fit in a page");

constexpr uint32_t SlotOffset(int slot) {
  return kFlashOffset + slot * FLASH_PAGE_SIZE;
}

const uint8_t* SlotData(int slot) {
  return reinterpret_cast<const uint8_t*>(XIP_BASE + SlotOffset(slot));
}

// CRC-32, as used by Ethernet
uint32_t Checksum(const Record& record) {
  const auto* const data = reinterpret_cast<const uint8_t*>(&record);
  uint32_t crc = 0xffffffff;
  for (size_t i = 0; i < offsetof(Record, checksum); ++i) {
    crc ^= data[i];
    for (int bit = 0; bit < 8; ++bit) {
      crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320 : 0);
    }
  }
  return ~crc;
}

bool IsErased(int slot, int num_slots) {
  const uint8_t* const data = SlotData(slot);
  for (size_t i = 0; i < num_slots * FLASH_PAGE_SIZE; ++i) {
    if (data[i] != 0xff) {
      return false;
    }
  }
  return true;
}

struct WriteRequest {
  uint32_t offset;
  bool erase;  // Erase the sector first
  const uint8_t* page;
};

// Runs while the other core and the interrupts are stopped
void WriteFlash(void* param) {
  const auto& request = *static_cast<const WriteRequest*>(param);
  if (request.erase) {
    flash_range_erase(request.offset, FLASH_SECTOR_SIZE);
  }
  flash_range_program(request.offset, request.page, FLASH_PAGE_SIZE);
}

}  // namespace

bool SettingsStore::Load(Settings* settings) {
  slot_ = -1;
  sequence_ = 0;
  for (int slot = 0; slot < kNumSlots; ++slot) {
    Record record;
    memcpy(&record, SlotData(slot), sizeof(record));
    if ((record.magic != kMagic) || (record.version != kVersion) ||
        (record.checksum != Checksum(record))) {
      continue;
    }
    if ((slot_ < 0) || (record.sequence > sequence_)) {
      slot_ = slot;
      sequence_ = record.sequence;
      *settings = record.settings;
    }
  }
  return slot_ >= 0;
}

bool SettingsStore::Save(const Settings& settings) {
  // Find the next empty slot. Skip slots with the remains of a failed write.
  int slot = slot_;
  do {
    slot = (slot + 1) % kNumSlots;
  } while ((slot % kSlotsPerSector != 0) && !IsErased(slot, 1));
  slot_ = slot;

  Record record = {kMagic, kVersion, ++sequence_, settings, 0};
  record.checksum = Checksum(record);
  uint8_t page[FLASH_PAGE_SIZE];
  memset(page, 0xff, sizeof(page));
  memcpy(page, &record, sizeof(record));

  WriteRequest request = {
      SlotOffset(slot),
      (slot % kSlotsPerSector == 0) && !IsErased(slot, kSlotsPerSector), page};
  if (flash_safe_execute(WriteFlash, &request, kTimeoutMs) != PICO_OK) {
    return false;
  }
  return memcmp(SlotData(slot), page, sizeof(page)) == 0;
}

}  // namespace usdr
