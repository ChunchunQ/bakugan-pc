// BAKUGAN: the files of a game given as a disc image (.iso), read in place (bakugan_iso.cpp).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct BakuganIsoFile
{
    std::string name; // lower case, "/" between folders: "asset/startup.xxx"
    uint64_t offset;  // in the image
    uint32_t size;
};

// Every file of the image; false when it is not an Xbox 360 game image.
bool BakuganIsoFiles(const std::wstring& iso, std::vector<BakuganIsoFile>& files);
