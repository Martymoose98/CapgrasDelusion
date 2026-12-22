#pragma once

#include <cstdint>

namespace tp::gx
{
class ResTexture;
}

namespace tp::tanda
{

struct Sprite;

/**
 * @brief Where the pictures inside a text come from. A text has the character 1 and then a number; what that number stands for is the
 * game's business (0x14083C930 asks a virtual function of the document's owner, read).
 */
class TextPictures
{
public:
    struct Picture
    {
        const Sprite* m_pSprite = nullptr; // null: nothing is shown
        const gx::ResTexture* m_pTexture = nullptr;
    };

    virtual ~TextPictures(void) = default;

    virtual Picture Find(uint32_t Number) const = 0;

    /** @brief Another number than before when texts have to ask again. Ours: retail's windows set their texts anew (0x1404A6800). */
    virtual uint32_t GetRevision(void) const noexcept = 0;
};

/** @brief For all texts from now on; null takes them away. */
void SetTextPictures(const TextPictures* pPictures) noexcept;
const TextPictures* GetTextPictures(void) noexcept;

} // namespace tp::tanda
