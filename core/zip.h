#pragma once
#include "util.h"
#include <functional>
#include <vector>
struct ZipEntry { std::string name; uint64_t off, csize, usize; uint32_t crc; uint16_t method; bool dir; };
using ReadAt = std::function<std::vector<uint8_t>(uint64_t off, uint64_t len)>;
std::vector<ZipEntry> zipList(uint64_t fileSize, const ReadAt& rd);
