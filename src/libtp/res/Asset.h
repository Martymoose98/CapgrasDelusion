#pragma once

namespace tp::res
{

class ResourcePack;

/**
 * @brief What a PACK is for, as an object: a material, a pass program. One for a PACK, chosen by the type of the object in its .xap.
 * Class name from RTTI (5 slots); that Init is slot 2 and Release slot 3 is read in the vtables of its classes.
 */
class Asset
{
public:
    Asset(void) = default;
    virtual ~Asset(void) = default;

    Asset(const Asset&) = delete;
    Asset& operator=(const Asset&) = delete;

    /** @brief Once the PACK's resources and the PACKs it depends on are ready. False for a damaged one, which is then left out; ours. */
    virtual bool Init(const ResourcePack& Pack) = 0;
};

} // namespace tp::res
