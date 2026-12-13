#include "global.h"
#include "battle.h"
#include "battle_anim.h"
#include "battle_controllers.h"
#include "battle_interface.h"
#include "battle_gimmick.h"
#include "battle_z_move.h"
#include "battle_setup.h"
#include "battle_util.h"
#include "item.h"
#include "palette.h"
#include "pokemon.h"
#include "sprite.h"
#include "util.h"
#include "test_runner.h"

#include "data/gimmicks.h"

// Populates the available gimmick bitfield and sets the first available option as the initial selection.
void AssignUsableGimmicks(void)
{
    for (enum BattlerId battler = 0; battler < gBattlersCount; ++battler)
    {
        gBattleStruct->gimmick.usableGimmick[battler] = GIMMICK_NONE;
        gBattleStruct->gimmick.availableGimmicks[battler] = 0;
        gBattleStruct->gimmick.selectedGimmicks[battler] = 0;
        gBattleStruct->gimmick.pendingGimmicks[battler] = 0;
        for (enum Gimmick gimmick = GIMMICK_MEGA; gimmick < GIMMICKS_COUNT; ++gimmick)
        {
            if (CanActivateGimmick(battler, gimmick))
            {
                gBattleStruct->gimmick.availableGimmicks[battler] |= (1u << gimmick);
                if (gBattleStruct->gimmick.usableGimmick[battler] == GIMMICK_NONE)
                    gBattleStruct->gimmick.usableGimmick[battler] = gimmick;
            }
        }
    }
}

// Returns whether a battler is able to use a gimmick. Checks consumption and gimmick specific functions.
bool32 CanActivateGimmick(enum BattlerId battler, enum Gimmick gimmick)
{
    u32 usedKinds = 0;
    u32 usedKindCount = 0;
    enum BattlerId i;
    enum Gimmick j;
    enum Gimmick requestedKind = (gimmick == GIMMICK_ULTRA_BURST) ? GIMMICK_Z_MOVE : gimmick;

    if (gimmick == GIMMICK_NONE || gimmick >= GIMMICKS_COUNT)
        return FALSE;

    // The whole battle may use at most two distinct gimmick kinds, and each kind only once.
    // Ultra Burst is grouped with Z-Moves as part of the Z-Power system.
    for (i = 0; i < gBattlersCount; ++i)
    {
        for (j = GIMMICK_MEGA; j < GIMMICKS_COUNT; ++j)
        {
            if (gBattleStruct->gimmick.activated[i][j])
            {
                enum Gimmick usedKind = (j == GIMMICK_ULTRA_BURST) ? GIMMICK_Z_MOVE : j;
                if (usedKind == requestedKind)
                    return FALSE;
                usedKinds |= 1u << usedKind;
            }
        }
    }

    for (j = GIMMICK_MEGA; j < GIMMICKS_COUNT; ++j)
    {
        if (usedKinds & (1u << j))
            usedKindCount++;
    }

    if (!(usedKinds & (1u << requestedKind)) && usedKindCount >= 2)
        return FALSE;

    // Ultra Burst remains exclusive with every other gimmick, as in the original expansion rules.
    if (gimmick == GIMMICK_ULTRA_BURST
        && gBattleStruct->gimmick.selectedGimmicks[battler] != 0
        && !(gBattleStruct->gimmick.selectedGimmicks[battler] & (1u << GIMMICK_ULTRA_BURST)))
        return FALSE;
    if (gimmick != GIMMICK_ULTRA_BURST
        && (gBattleStruct->gimmick.selectedGimmicks[battler] & (1u << GIMMICK_ULTRA_BURST)))
        return FALSE;

    // A single Pokemon may select two different gimmicks for the same turn.
    // Do not allow a third selection, or the Mega + Gigantamax combination.
    {
        u8 selected = gBattleStruct->gimmick.selectedGimmicks[battler];
        u32 selectedKinds = 0;
        u32 selectedCount = 0;
        for (j = GIMMICK_MEGA; j < GIMMICKS_COUNT; ++j)
        {
            if (selected & (1u << j))
            {
                enum Gimmick selectedKind = (j == GIMMICK_ULTRA_BURST) ? GIMMICK_Z_MOVE : j;
                selectedKinds |= 1u << selectedKind;
            }
        }
        for (j = GIMMICK_MEGA; j < GIMMICKS_COUNT; ++j)
        {
            if (selectedKinds & (1u << j))
                selectedCount++;
        }
        if (!(selected & (1u << gimmick))
            && ((selectedKinds & (1u << requestedKind)) || selectedCount >= 2))
            return FALSE;
        if (CanBecomeGigantamax(battler)
            && (((gimmick == GIMMICK_MEGA) && (selected & (1u << GIMMICK_DYNAMAX)))
             || ((gimmick == GIMMICK_DYNAMAX) && (selected & (1u << GIMMICK_MEGA)))))
            return FALSE;
    }

    return gGimmicksInfo[gimmick].CanActivate != NULL && gGimmicksInfo[gimmick].CanActivate(battler);
}

// Returns whether the player has a gimmick selected while in the move selection menu.
bool32 IsGimmickSelected(enum BattlerId battler, enum Gimmick gimmick)
{
    // There's no player select in tests, but some gimmicks need to test choice before they are fully activated.
    #if TESTING
    return (gBattleStruct->gimmick.toActivate & (1u << battler))
        && ((gBattleStruct->gimmick.selectedGimmicks[battler] & (1u << gimmick))
            || gBattleStruct->gimmick.usableGimmick[battler] == gimmick);
    #else
    return (gBattleStruct->gimmick.selectedGimmicks[battler] & (1u << gimmick)) != 0;
    #endif
}

// Sets a battler as having a gimmick active using their party index.
void SetActiveGimmick(enum BattlerId battler, enum Gimmick gimmick)
{
    u8 *primary = &gBattleStruct->gimmick.activeGimmick[GetBattlerTrainer(battler)][gBattlerPartyIndexes[battler]];
    u8 *secondary = &gBattleStruct->gimmick.secondaryActiveGimmick[GetBattlerTrainer(battler)][gBattlerPartyIndexes[battler]];

    if (gimmick == GIMMICK_NONE)
    {
        *primary = GIMMICK_NONE;
        *secondary = GIMMICK_NONE;
    }
    else if (*primary != gimmick && *secondary != gimmick)
    {
        if (*primary == GIMMICK_NONE)
            *primary = gimmick;
        else if (*secondary == GIMMICK_NONE)
            *secondary = gimmick;
    }
}

// Returns an active gimmick using priority for legacy callers that expect one value.
enum Gimmick GetActiveGimmick(enum BattlerId battler)
{
    u8 primary = gBattleStruct->gimmick.activeGimmick[GetBattlerTrainer(battler)][gBattlerPartyIndexes[battler]];
    u8 secondary = gBattleStruct->gimmick.secondaryActiveGimmick[GetBattlerTrainer(battler)][gBattlerPartyIndexes[battler]];
    // Prefer move-specific gimmicks for legacy code that expects one active value.
    if (primary == GIMMICK_Z_MOVE || secondary == GIMMICK_Z_MOVE)
        return GIMMICK_Z_MOVE;
    if (primary == GIMMICK_DYNAMAX || secondary == GIMMICK_DYNAMAX)
        return GIMMICK_DYNAMAX;
    if (primary == GIMMICK_TERA || secondary == GIMMICK_TERA)
        return GIMMICK_TERA;
    if (primary == GIMMICK_ULTRA_BURST || secondary == GIMMICK_ULTRA_BURST)
        return GIMMICK_ULTRA_BURST;
    return primary != GIMMICK_NONE ? primary : secondary;
}

// Returns whether the battler currently has the specified gimmick active.
bool32 HasActiveGimmick(enum BattlerId battler, enum Gimmick gimmick)
{
    u8 primary = gBattleStruct->gimmick.activeGimmick[GetBattlerTrainer(battler)][gBattlerPartyIndexes[battler]];
    u8 secondary = gBattleStruct->gimmick.secondaryActiveGimmick[GetBattlerTrainer(battler)][gBattlerPartyIndexes[battler]];
    return gimmick != GIMMICK_NONE && (primary == gimmick || secondary == gimmick);
}

// Clears only the requested gimmick, preserving a different active gimmick.
void ClearActiveGimmick(enum BattlerId battler, enum Gimmick gimmick)
{
    u8 *primary = &gBattleStruct->gimmick.activeGimmick[GetBattlerTrainer(battler)][gBattlerPartyIndexes[battler]];
    u8 *secondary = &gBattleStruct->gimmick.secondaryActiveGimmick[GetBattlerTrainer(battler)][gBattlerPartyIndexes[battler]];

    if (*primary == gimmick)
    {
        *primary = *secondary;
        *secondary = GIMMICK_NONE;
    }
    else if (*secondary == gimmick)
        *secondary = GIMMICK_NONE;
}

bool32 ShouldTrainerBattlerUseGimmick(enum BattlerId battler, enum Gimmick gimmick)
{
    // There are no trainer party settings in battles, but the AI needs to know which gimmick to use.
    #if TESTING
    return gimmick == TestRunner_Battle_GetChosenGimmick(GetBattlerTrainer(battler), gBattlerPartyIndexes[battler]);
    #else

    // The player can bypass these checks because they can choose through the controller.
    if (IsOnPlayerSide(battler) && !(HasAnyBattleFlags(BATTLE_TYPE_MULTI) && GetBattlerPosition(battler) == B_POSITION_PLAYER_RIGHT))
        return TRUE;

    // When reading trainer party data, we load invalid values in struct Pokemon to indicate the gimmick should not be used
    struct Pokemon *mon = GetBattlerMon(battler);
    if (gimmick == GIMMICK_TERA && GetMonData(mon, MON_DATA_TERA_TYPE) != TYPE_MYSTERY)
        return TRUE;
    if (gimmick == GIMMICK_DYNAMAX && GetMonData(mon, MON_DATA_DYNAMAX_LEVEL) != BLOCK_AI_DYNAMAX)
        return TRUE;
    #endif

    return FALSE;
}

// Returns whether a trainer has used a gimmick during a battle.
bool32 HasTrainerUsedGimmick(enum BattlerId battler, enum Gimmick gimmick)
{
    if (IsDoubleBattle() && (IsPartnerMonFromSameTrainer(battler) || (gimmick == GIMMICK_DYNAMAX)))
    {
        enum BattlerId partner = GetPartnerBattler(battler);
        if (gBattleStruct->gimmick.activated[partner][gimmick]
         || ((gBattleStruct->gimmick.toActivate & (1u << partner)) && (gBattleStruct->gimmick.pendingGimmicks[partner] & (1u << gimmick))))
            return TRUE;
    }

    return gBattleStruct->gimmick.activated[battler][gimmick];
}

// Sets a gimmick as used by a trainer with checks for Multi Battles.
void SetGimmickAsActivated(enum BattlerId battler, enum Gimmick gimmick)
{
    gBattleStruct->gimmick.activatedThisTurn |= 1u << battler;
    gBattleStruct->gimmick.activated[battler][gimmick] = TRUE;
    if (IsDoubleBattle() && (IsPartnerMonFromSameTrainer(battler) || (gimmick == GIMMICK_DYNAMAX)))
        gBattleStruct->gimmick.activated[GetPartnerBattler(battler)][gimmick] = TRUE;
}

#define SINGLES_GIMMICK_TRIGGER_POS_X_OPTIMAL (30)
#define SINGLES_GIMMICK_TRIGGER_POS_X_PRIORITY (31)
#define SINGLES_GIMMICK_TRIGGER_POS_X_SLIDE (15)
#define SINGLES_GIMMICK_TRIGGER_POS_Y_DIFF (-5)

#define DOUBLES_GIMMICK_TRIGGER_POS_X_OPTIMAL (30)
#define DOUBLES_GIMMICK_TRIGGER_POS_X_PRIORITY (31)
#define DOUBLES_GIMMICK_TRIGGER_POS_X_SLIDE (15)
#define DOUBLES_GIMMICK_TRIGGER_POS_Y_DIFF (-2)

#define tBattler    data[0]
#define tHide       data[1]

void ChangeGimmickTriggerSprite(u32 spriteId, u32 animId)
{
    StartSpriteAnim(&gSprites[spriteId], animId);
}

void CreateGimmickTriggerSprite(enum BattlerId battler)
{
    const struct GimmickInfo * gimmick = &gGimmicksInfo[gBattleStruct->gimmick.usableGimmick[battler]];

    // Exit if there shouldn't be a sprite produced.
    if (!IsOnPlayerSide(battler)
     || gBattleStruct->gimmick.usableGimmick[battler] == GIMMICK_NONE
     || gimmick->triggerSheet == NULL
     || HasTrainerUsedGimmick(battler, gBattleStruct->gimmick.usableGimmick[battler]))
    {
        return;
    }

    LoadSpritePalette(gimmick->triggerPal);
    if (GetSpriteTileStartByTag(TAG_GIMMICK_TRIGGER_TILE) == 0xFFFF)
        LoadSpriteSheet(gimmick->triggerSheet);

    if (gBattleStruct->gimmick.triggerSpriteId == 0xFF)
    {
        if (GetBattlerCoordsIndex(battler) == BATTLE_COORDS_DOUBLES)
            gBattleStruct->gimmick.triggerSpriteId = CreateSprite(gimmick->triggerTemplate,
                                                                  gSprites[gHealthboxSpriteIds[battler]].x - DOUBLES_GIMMICK_TRIGGER_POS_X_SLIDE,
                                                                  gSprites[gHealthboxSpriteIds[battler]].y - DOUBLES_GIMMICK_TRIGGER_POS_Y_DIFF, 0);
        else
            gBattleStruct->gimmick.triggerSpriteId = CreateSprite(gimmick->triggerTemplate,
                                                                  gSprites[gHealthboxSpriteIds[battler]].x - SINGLES_GIMMICK_TRIGGER_POS_X_SLIDE,
                                                                  gSprites[gHealthboxSpriteIds[battler]].y - SINGLES_GIMMICK_TRIGGER_POS_Y_DIFF, 0);
    }

    gSprites[gBattleStruct->gimmick.triggerSpriteId].tBattler = battler;
    gSprites[gBattleStruct->gimmick.triggerSpriteId].tHide = FALSE;

    ChangeGimmickTriggerSprite(gBattleStruct->gimmick.triggerSpriteId, 0);
}

bool32 IsGimmickTriggerSpriteActive(void)
{
    if (GetSpriteTileStartByTag(TAG_GIMMICK_TRIGGER_TILE) == 0xFFFF)
        return FALSE;

    if (IndexOfSpritePaletteTag(TAG_GIMMICK_TRIGGER_PAL) != 0xFF)
        return TRUE;

    return FALSE;
}

bool32 IsGimmickTriggerSpriteMatchingBattler(enum BattlerId battler)
{
    if (battler == gSprites[gBattleStruct->gimmick.triggerSpriteId].tBattler)
        return TRUE;

    return FALSE;
}

void HideGimmickTriggerSprite(void)
{
    if (gBattleStruct->gimmick.triggerSpriteId != 0xFF)
    {
        ChangeGimmickTriggerSprite(gBattleStruct->gimmick.triggerSpriteId, 0);
        gSprites[gBattleStruct->gimmick.triggerSpriteId].tHide = TRUE;
    }
}

void DestroyGimmickTriggerSprite(void)
{
    FreeSpritePaletteByTag(TAG_GIMMICK_TRIGGER_PAL);
    FreeSpriteTilesByTag(TAG_GIMMICK_TRIGGER_TILE);
    if (gBattleStruct->gimmick.triggerSpriteId != 0xFF)
        DestroySprite(&gSprites[gBattleStruct->gimmick.triggerSpriteId]);
    gBattleStruct->gimmick.triggerSpriteId = 0xFF;
}

static void SpriteCb_GimmickTrigger(struct Sprite *sprite)
{
    s32 xSlide, xPriority, xOptimal;
    s32 yDiff;
    s32 xHealthbox = gSprites[gHealthboxSpriteIds[sprite->tBattler]].x;

    if (GetBattlerCoordsIndex(sprite->tBattler) == BATTLE_COORDS_DOUBLES)
    {
        xSlide = DOUBLES_GIMMICK_TRIGGER_POS_X_SLIDE;
        xPriority = DOUBLES_GIMMICK_TRIGGER_POS_X_PRIORITY;
        xOptimal = DOUBLES_GIMMICK_TRIGGER_POS_X_OPTIMAL;
        yDiff = DOUBLES_GIMMICK_TRIGGER_POS_Y_DIFF;
    }
    else
    {
        xSlide = SINGLES_GIMMICK_TRIGGER_POS_X_SLIDE;
        xPriority = SINGLES_GIMMICK_TRIGGER_POS_X_PRIORITY;
        xOptimal = SINGLES_GIMMICK_TRIGGER_POS_X_OPTIMAL;
        yDiff = SINGLES_GIMMICK_TRIGGER_POS_Y_DIFF;
    }

    if (sprite->tHide)
    {
        if (sprite->x < xHealthbox - xSlide)
            sprite->x++;

        if (sprite->x >= xHealthbox - xPriority)
            sprite->oam.priority = 2;
        else
            sprite->oam.priority = 1;

        sprite->y = gSprites[gHealthboxSpriteIds[sprite->tBattler]].y - yDiff;
        sprite->y2 = gSprites[gHealthboxSpriteIds[sprite->tBattler]].y2 - yDiff;
        if (sprite->x == xHealthbox - xSlide)
            DestroyGimmickTriggerSprite();
    }
    else
    {
        // Edge case: in doubles, if selecting move and next mon's action too fast, the second battler's gimmick icon uses the x from the first battler's gimmick icon
        if (sprite->y != gSprites[gHealthboxSpriteIds[sprite->tBattler]].y - yDiff)
            sprite->x = xHealthbox - xSlide;

        if (sprite->x > xHealthbox - xOptimal)
            sprite->x--;

        if (sprite->x >= xHealthbox - xPriority)
            sprite->oam.priority = 2;
        else
            sprite->oam.priority = 1;

        sprite->y = gSprites[gHealthboxSpriteIds[sprite->tBattler]].y - yDiff;
        sprite->y2 = gSprites[gHealthboxSpriteIds[sprite->tBattler]].y2 - yDiff;
    }
}

#undef tBattler
#undef tHide

// for sprite data fields
#define tBattler        data[0]
#define tPosX           data[2]
#define tLevelXDelta    data[3] // X position depends whether level has 3, 2 or 1 digit

// data fields for healthboxMain
// oam.affineParam holds healthboxRight spriteId
#define hMain_Battler               data[6]

void LoadIndicatorSpritesGfx(void)
{
    LoadSpritePalette(&sSpritePalette_MiscIndicator);
    LoadSpritePalette(&sSpritePalette_MegaIndicator);
    LoadSpritePalette(&sSpritePalette_TeraIndicator);
}

static void SpriteCb_GimmickIndicator(struct Sprite *sprite)
{
    enum BattlerId battler = sprite->tBattler;

    sprite->x = gSprites[gHealthboxSpriteIds[battler]].x + sprite->tPosX + sprite->tLevelXDelta;
    sprite->x2 = gSprites[gHealthboxSpriteIds[battler]].x2;
    sprite->y2 = gSprites[gHealthboxSpriteIds[battler]].y2;
}

static inline u32 GetIndicatorSpriteId(u32 healthboxId)
{
    return gBattleStruct->gimmick.indicatorSpriteId[gSprites[healthboxId].hMain_Battler];
}

const u32 *GetIndicatorSpriteSrc(enum BattlerId battler)
{
    enum Gimmick gimmick = GetActiveGimmick(battler);

    if (IsBattlerPrimalReverted(battler))
    {
        if (gBattleMons[battler].species == SPECIES_GROUDON_PRIMAL)
            return (u32 *)&sOmegaIndicatorGfx;
        else
            return (u32 *)&sAlphaIndicatorGfx;
    }

    if (gimmick == GIMMICK_TERA) // special case
        return (u32 *)sTeraIndicatorDataPtrs[GetBattlerTeraType(battler)];

    if (gGimmicksInfo[gimmick].indicatorData != NULL)
        return (u32 *)gGimmicksInfo[gimmick].indicatorData;

    return NULL;
}

const u32 *GetTeraIndicatorSpriteSrc(enum Type type)
{
    if (type >= ARRAY_COUNT(sTeraIndicatorDataPtrs))
        type = TYPE_NORMAL;
    return (const u32 *)sTeraIndicatorDataPtrs[type];
}

u32 GetIndicatorPalTag(enum BattlerId battler)
{
    enum Gimmick gimmick = GetActiveGimmick(battler);
    if (IsBattlerPrimalReverted(battler))
        return TAG_MISC_INDICATOR_PAL;
    else if (gGimmicksInfo[gimmick].indicatorPalTag != 0)
        return gGimmicksInfo[gimmick].indicatorPalTag;
    else
        return TAG_NONE;
}

#define INDICATOR_SIZE (8 * 16 / 2)

void UpdateIndicatorVisibilityAndType(u32 healthboxId, bool32 invisible)
{
    enum BattlerId battler = gSprites[healthboxId].hMain_Battler;
    u32 palTag = GetIndicatorPalTag(battler);
    struct Sprite *sprite = &gSprites[GetIndicatorSpriteId(healthboxId)];

    if (GetIndicatorSpriteId(healthboxId) == 0) // safari zone means the player doesn't have an indicator sprite id
        return;

    if (palTag != TAG_NONE)
    {
        sprite->oam.paletteNum = IndexOfSpritePaletteTag(palTag);
        sprite->invisible = invisible;

        u32 *dst = (u32 *)(OBJ_VRAM0 + TILE_SIZE_4BPP * GetSpriteTileStartByTag(BATTLER_INDICATOR_TAG + battler));

        const u32 *src = GetIndicatorSpriteSrc(battler);

        for (u32 i = 0; i < INDICATOR_SIZE / 4; i++)
            dst[i] = src[i];
    }
    else // in case of error
    {
        sprite->invisible = TRUE;
    }
}

#undef INDICATOR_SIZE

void UpdateIndicatorOamPriority(u32 healthboxId, u32 oamPriority)
{
    gSprites[GetIndicatorSpriteId(healthboxId)].oam.priority = oamPriority;
}

void UpdateIndicatorLevelData(u32 healthboxId, u32 level)
{
    s32 xDelta = 0;

    if (level >= 100)
        xDelta -= 4;
    else if (level < 10)
        xDelta += 5;

    gSprites[GetIndicatorSpriteId(healthboxId)].tLevelXDelta = xDelta;
}

static const s8 sIndicatorPositions[][2] =
{
    [B_POSITION_PLAYER_LEFT] = {49, -9},
    [B_POSITION_OPPONENT_LEFT] = {40, -9},
    [B_POSITION_PLAYER_RIGHT] = {48, -9},
    [B_POSITION_OPPONENT_RIGHT] = {40, -9},
};

void CreateIndicatorSprite(enum BattlerId battler)
{
    enum BattlerPosition position;
    u32 spriteId;
    s16 xHealthbox = 0, x = 0, y = 0;

    position = GetBattlerPosition(battler);
    GetBattlerHealthboxCoords(battler, &xHealthbox, &y);

    x = sIndicatorPositions[position][0];
    y += sIndicatorPositions[position][1];

    LoadSpriteSheet(&sBattler_GimmickSpritesheets[battler]);
    spriteId = CreateSprite(&(sSpriteTemplate_BattlerIndicators[battler]), 0, y, 0);
    gBattleStruct->gimmick.indicatorSpriteId[battler] = spriteId;
    gSprites[spriteId].tBattler = battler;
    gSprites[spriteId].tPosX = x;
    gSprites[spriteId].invisible = FALSE;
}

bool32 HasPlayerUnlockedGimmick(enum Gimmick gimmick)
{
    switch (gimmick)
    {
    default:
        return FALSE;
    case GIMMICK_MEGA:
        return CheckBagHasItem(ITEM_MEGA_RING, 1);
    case GIMMICK_ULTRA_BURST:
    case GIMMICK_Z_MOVE:
        return CheckBagHasItem(ITEM_Z_POWER_RING, 1);
    case GIMMICK_DYNAMAX:
        return CheckBagHasItem(ITEM_DYNAMAX_BAND, 1);
    case GIMMICK_TERA:
        return CheckBagHasItem(ITEM_TERA_ORB, 1);
    }
}

#undef tBattler
#undef tPosX
#undef tLevelXDelta

#undef hMain_Battler
