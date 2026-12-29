// cover_art.h - cover pictures on menu cards: cover.png in a game or category folder, plus optional extra frames
// cover2.png .. cover6.png that are switched every kFrameMs (a small animation). LVGL task only.
#pragma once
#include "lvgl.h"

namespace CoverArt {

constexpr int kMaxFrames = 6;
constexpr int kFrameMs = 500;

// Replaces the icon of a Theme::menuCard with the cover found in `dir`. False (card untouched) when there is no
// usable cover.png; further frames that are missing or invalid simply end the animation. The images and their
// timer are freed together with the card.
bool apply(lv_obj_t *card, const char *dir);

}  // namespace CoverArt
