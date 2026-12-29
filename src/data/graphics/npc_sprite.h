const u32 gNpcPic_test[] = INCGFX_U32("graphics/character_heads/Luoxi.png", ".4bpp.lz");
const u16 gNpcPal_test[] = INCGFX_U16("graphics/character_heads/Luoxi.png", ".gbapal");

const u32 gNpcPic_KaiYi[] = INCGFX_U32("graphics/character_heads/Kaiyi.png", ".4bpp.lz");
const u16 gNpcPal_KaiYi[] = INCGFX_U16("graphics/character_heads/Kaiyi.png", ".gbapal");

const u32 gNpcPic_Xiaoxuan[] = INCGFX_U32("graphics/character_heads/Xiaoxuan.png", ".4bpp.lz");
const u16 gNpcPal_Xiaoxuan[] = INCGFX_U16("graphics/character_heads/Xiaoxuan.png", ".gbapal");

const u32 gNpcPic_Yanxing[] = INCGFX_U32("graphics/character_heads/Yanxing.png", ".4bpp.lz");
const u16 gNpcPal_Yanxing[] = INCGFX_U16("graphics/character_heads/Yanxing.png", ".gbapal");

const u32 gNpcPic_frame[] = INCGFX_U32("graphics/character_heads/frame.png", ".4bpp.lz");
const u16 gNpcPal_frame[] = INCGFX_U16("graphics/character_heads/frame.png", ".gbapal");

const u32 gNpcPic_Mom[] = INCGFX_U32("graphics/character_heads/Mom.png", ".4bpp.lz");
const u16 gNpcPal_Mom[] = INCGFX_U16("graphics/character_heads/Mom.png", ".gbapal");

const u32 gNpcPic_MD[] = INCGFX_U32("graphics/character_heads/MD.png", ".4bpp.lz");
const u16 gNpcPal_MD[] = INCGFX_U16("graphics/character_heads/MD.png", ".gbapal");

#define NPC_PICTURE_SIZE (64 * 64 / 2)

struct NPCSpriteData
{
    struct CompressedSpriteSheet frontPic;
    const u16 *palette;
};

const struct NPCSpriteData gNPCSpriteTable[] =
{
    {
        .frontPic = {gNpcPic_test, NPC_PICTURE_SIZE, 0},
        .palette = gNpcPal_test
    },
    {
        .frontPic = {gNpcPic_KaiYi, NPC_PICTURE_SIZE, 1},
        .palette = gNpcPal_KaiYi
    },
    {
        .frontPic = {gNpcPic_Xiaoxuan, NPC_PICTURE_SIZE, 2},
        .palette = gNpcPal_Xiaoxuan
    },
    {
        .frontPic = {gNpcPic_Yanxing, NPC_PICTURE_SIZE, 3},
        .palette = gNpcPal_Yanxing
    },
    {
        .frontPic = {gNpcPic_frame, NPC_PICTURE_SIZE, 4},
        .palette = gNpcPal_frame
    },
    {
        .frontPic = {gNpcPic_Mom, NPC_PICTURE_SIZE, 5},
        .palette = gNpcPal_Mom
    },
    {
        .frontPic = {gNpcPic_MD, NPC_PICTURE_SIZE, 6},
        .palette = gNpcPal_MD
    }
};
