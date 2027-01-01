
#pragma once

#include "tjsCommHead.h"
#include "CharacterData.h"
#include "FontRasterizer.h"

#include <map>
#include <memory>
#include <string>

class FreeTypeFontRasterizer : public FontRasterizer {
    tjs_int RefCount;
    class tFreeTypeFace *Face; //!< 現在の Face（Faces が所有）
    // Scripts switch between a few fonts all the time; keep them open.
    std::map<std::u16string, std::unique_ptr<class tFreeTypeFace>> Faces;
    class tFreeTypeFace *FaceFallback = nullptr;
    class tTVPNativeBaseBitmap *LastBitmap;
    tTVPFont CurrentFont;
    void ApplyFallbackFace();

public:
    FreeTypeFontRasterizer();
    ~FreeTypeFontRasterizer() override;
    void AddRef() override;
    void Release() override;
    void ApplyFont(class tTVPNativeBaseBitmap *bmp, bool force) override;
    void ApplyFont(const struct tTVPFont &font) override;
    void GetTextExtent(tTVPCharCode ch, tjs_int &w, tjs_int &h) override;
    tjs_int GetAscentHeight() override;
    tTVPCharacterData *GetBitmap(const tTVPFontAndCharacterData &font,
                                 tjs_int aofsx, tjs_int aofsy) override;
    void GetGlyphDrawRect(const ttstr &text, struct tTVPRect &area) override;
};
