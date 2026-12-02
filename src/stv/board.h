#pragma once
#include <cstdint>
#include <string>
#include <filesystem>
extern std::filesystem::path enhanced_data_track;
void stv_enhanced_media(bool music, bool bullets);

struct SH2Context;

bool stv_load_roms(const std::filesystem::path& cartridge_path, std::string& error);
bool stv_open(const std::string& cartridge, std::string& error);
extern bool stv_oubu;
void stv_boot(SH2Context& cpu);
uint32_t stv_rom_read(uint32_t address, int size);
void stv_reset_io();
uint32_t stv_io_read(uint32_t address, int size);
uint32_t stv_backup_read(uint32_t address, int size);
void stv_backup_write(uint32_t address, uint32_t value, int size);
void stv_io_write(uint32_t address, uint32_t value, int size);
uint8_t stv_pins(unsigned port, uint8_t output, uint8_t direction);
void stv_system_reset();
void stv_video_clock_reset(uint64_t resume_at);
uint64_t stv_video_next_vsync();
void stv_save();
void stv_backup_vblank();
void stv_clock_read(uint8_t* registers);
void stv_clock_set(const uint8_t* registers);
