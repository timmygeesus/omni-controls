// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: pictures drawn at points in the level (world_markers.h).
#include "rac1/world_markers.h"

#include "rac1/data/weapons.h"
#include "rac1/game_access.h"
#include "rac1/overlay.h"
#include "rac1/pack_picture.h"

namespace omni_controls::rac1::world_markers {

namespace {
constexpr int kPictureSide = 256;  // pixels: sharp at the biggest a marker is drawn (about 36 of 448 high)

bool s_take = false;     // "Green markers stay on their enemies": the game's queued green markers drawn here
int s_ids[G1_CROSSHAIR_COUNT] = {};  // each k_g1_crosshairs line's overlay picture, 0 none
Marker s_next[kMost] = {};  // this tick's, being gathered
int s_next_count = 0;
Marker s_drawn[kMost] = {};  // the last tick's, drawn each frame
int s_drawn_count = 0;

int picture_id(int picture) {
    for (int i = 0; i < G1_CROSSHAIR_COUNT; ++i) {
        if (k_g1_crosshairs[i].picture == picture) {
            return s_ids[i];
        }
    }
    return 0;
}

// The game's colour word (alpha, blue, green, red) as the overlay's 0xRRGGBBAA.
std::uint32_t rgba_of(std::uint32_t c) {
    return ((c & 0xFFu) << 24) | (((c >> 8) & 0xFFu) << 16) | (((c >> 16) & 0xFFu) << 8) | ((c >> 24) & 0xFFu);
}

void draw(void* /*user*/, const openrac_overlay* o) {
    if (s_drawn_count == 0 || o == nullptr || o->project == nullptr
        || openrac::overlay_layer(o) != OPENRAC_OVERLAY_LAYER_TOP) {
        return;
    }
    for (int i = 0; i < s_drawn_count; ++i) {
        const Marker& m = s_drawn[i];
        const int id = picture_id(m.picture);
        float x = 0.0f, y = 0.0f;
        if (id != 0 && m.scale > 0.0f && o->project(o->context, m.point, &x, &y)) {
            const float side = G1_RETICLE_SIDE * m.scale;
            openrac::overlay_image(o, id, x, y, side, side, m.angle, rgba_of(m.colour));
        }
    }
}

// The reticle queue's entries one by one (game::gaddr each); `each` false stops.
template <class Each>
void each_queued(Each each) {
    using namespace game;
    if (disc().reticle_queue == 0) {
        return;
    }
    const gaddr q = level_at(disc().reticle_queue);
    const int n = peek<std::int32_t>(q + G1_RETICLE_COUNT);
    for (int i = 0; i < n && i < G1_RETICLE_QUEUE_MOST; ++i) {
        if (!each(q + G1_RETICLE_ENTRY * static_cast<std::uint32_t>(i))) {
            return;
        }
    }
}

// Whether an entry is a green target marker (placed in the level, a green marker's colour) of a picture drawn here.
bool takeable(game::gaddr e) {
    using namespace game;
    return peek<std::int16_t>(e + G1_RETICLE_PLACED) != 0 && g1_green_marker(peek<std::uint32_t>(e + G1_RETICLE_COLOUR))
           && picture_id(peek<std::int32_t>(e + G1_RETICLE_PICTURE)) != 0;
}

// Every green target marker the game queued (its own or the mod's, lock_cam.cpp) moved here: into this tick's
// list as the game made it, out of the queue (the rest keep their order).
void take_all_queued() {
    using namespace game;
    if (disc().reticle_queue == 0) {
        return;
    }
    const gaddr q = level_at(disc().reticle_queue);
    const int n = peek<std::int32_t>(q + G1_RETICLE_COUNT);
    if (n <= 0 || n > G1_RETICLE_QUEUE_MOST) {
        return;
    }
    int kept = 0;
    for (int i = 0; i < n; ++i) {
        const gaddr e = q + G1_RETICLE_ENTRY * static_cast<std::uint32_t>(i);
        if (takeable(e) && s_next_count < kMost) {
            Marker& m = s_next[s_next_count++];
            peek3(e + G1_RETICLE_POINT, m.point);
            m.scale = peek<float>(e + G1_RETICLE_SCALE);
            m.colour = peek<std::uint32_t>(e + G1_RETICLE_COLOUR);
            m.picture = peek<std::int32_t>(e + G1_RETICLE_PICTURE);
            m.angle = peek<float>(e + G1_RETICLE_TURN);
            continue;
        }
        if (kept != i) {
            const gaddr to = q + G1_RETICLE_ENTRY * static_cast<std::uint32_t>(kept);
            for (std::uint32_t w = 0; w < G1_RETICLE_ENTRY; w += 4) {
                poke<std::uint32_t>(to + w, peek<std::uint32_t>(e + w));
            }
        }
        ++kept;
    }
    if (kept != n) {
        poke<std::int32_t>(q + G1_RETICLE_COUNT, kept);
    }
}
}  // namespace

bool load(openrac::Mod& mod, bool take_queued, bool needed, std::string& why) {
    s_take = false;
    s_next_count = s_drawn_count = 0;
    if (!take_queued && !needed) {
        return true;
    }
    int loaded = 0;
    std::string missing;
    for (int i = 0; i < G1_CROSSHAIR_COUNT; ++i) {
        const char* folder = k_g1_crosshairs[i].pack_folder;
        if (folder == nullptr || s_ids[i] != 0) {
            loaded += s_ids[i] != 0 ? 1 : 0;
            continue;
        }
        std::string no;
        s_ids[i] = pack_picture::load(mod, folder, "", kPictureSide, G1_RETICLE_UPSIDE_DOWN, no);
        if (s_ids[i] != 0) {
            ++loaded;
        } else {
            missing += std::string(missing.empty() ? "" : "; ") + k_g1_crosshairs[i].used_by + ": " + no;
        }
    }
    if (!missing.empty()) {
        why = "Markers the game draws itself for (" + missing + ").";
    }
    if (loaded == 0) {
        return false;
    }
    s_take = take_queued;
    overlay::add(draw);
    return true;
}

void stop() {
    s_take = false;
    for (int& id : s_ids) {
        id = 0;
    }
    s_next_count = s_drawn_count = 0;
}

bool drawable(int picture) {
    return picture_id(picture) != 0;
}

bool queued(int picture) {
    bool found = false;
    each_queued([&](game::gaddr e) {
        found = game::peek<std::int32_t>(e + G1_RETICLE_PICTURE) == picture
                && game::peek<std::int16_t>(e + G1_RETICLE_PLACED) != 0
                && g1_green_marker(game::peek<std::uint32_t>(e + G1_RETICLE_COLOUR));
        return !found;
    });
    return found;
}

void add(const Marker& m) {
    if (s_next_count < kMost) {
        s_next[s_next_count++] = m;
    }
}

void after_level_tick() {
    if (s_take) {
        take_all_queued();
    }
    for (int i = 0; i < s_next_count; ++i) {
        s_drawn[i] = s_next[i];
    }
    s_drawn_count = s_next_count;
    s_next_count = 0;
}

}  // namespace omni_controls::rac1::world_markers
