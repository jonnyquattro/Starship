#include "MessageLookupFactory.h"
#include "../type/Message.h"
#include "spdlog/spdlog.h"
#include "resourcebridge.h"
#include "ResourceUtil.h"

namespace SF64 {
std::shared_ptr<Ship::IResource> ResourceFactoryBinaryMessageLookupV0::ReadResource(std::shared_ptr<Ship::File> file,
                                                                                    std::shared_ptr<Ship::ResourceInitData> initData) {
    if (!FileHasValidFormatAndReader(file, initData)) {
        return nullptr;
    }

    auto table = std::make_shared<MessageLookup>(initData);
    auto reader = std::get<std::shared_ptr<Ship::BinaryReader>>(file->Reader);
    auto count = reader->ReadUInt32();
    if (count == 0) {
        return nullptr;
    }

    for (uint32_t i = 0; i < count - 1; i++) {
        auto id = reader->ReadInt32();
        auto crc = reader->ReadUInt64();

        uint16_t* ptr = LoadChild<uint16_t*>(crc);
        const char* name = ResourceGetNameByCrc(crc);
        if (ptr == nullptr || name == nullptr) {
            return nullptr;
        }
        table->mLookupTable.push_back({ id, ptr, strdup(name) });
    }

    // Native message lookup walks until this sentinel. The serialized table
    // includes it in count, but its null pointers must be reconstructed locally.
    auto sentinelId = reader->ReadInt32();
    reader->ReadUInt64();
    if (sentinelId != -1) {
        return nullptr;
    }
    table->mLookupTable.push_back({ -1, nullptr, nullptr });

    return table;
}
} // namespace LUS
