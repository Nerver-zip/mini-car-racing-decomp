// Things that more than one track uses: vehicles, buildings, people, cargo.
// Sizes fit the game's cars, which are about .42 long.
#pragma once

#include "kit.hpp"

namespace studio {

// ---- vehicles -------------------------------------------------------------------

struct CarParts {
    int glass{}, tyre{}, lamp{}, tail{}, trim{}, pale{};
};
CarParts car_parts(Work &work, bool lights_on = false);
enum class Vehicle { saloon, sports, van, pickup, bus, truck };
// Stands on the ground of `f`, facing its local x axis.
void vehicle(Mesh &mesh, const Frame &f, Vehicle kind, int body, const CarParts &parts,
             float scale = 1.F);

// ---- buildings ------------------------------------------------------------------

struct Windows {
    V wall{rgb(0x8a8378)};
    V pane{rgb(0x1c2a38)};
    V lit{rgb(0xffd68a)};
    float share{0}; // of windows with light in them
    float strength{1.6F};
    float width{.12F}, height{.16F}; // of one window with the wall around it
    float fill_x{.6F}, fill_y{.6F}; // how much of that is glass
    float mirror{.12F};
    int seed{1};
};
Paint windows(const Windows &look); // for the sides of boxes; tops are plain wall
struct Tower {
    int wall{}, roof{}, detail{};
    float parapet{.03F};
    int things{3}; // on the roof
};
// A box with a roof edge and machines on top.
void tower(Mesh &mesh, const Frame &f, V size, const Tower &look, Random &random);
// A house with a gabled roof; x along the ridge.
void house(Mesh &mesh, const Frame &f, V size, int wall, int roof, int window, int trim,
           float pitch = .42F, float eave = .05F);
Paint tiles(V color, float width = .05F, float row = .06F);

// ---- people and cargo -------------------------------------------------------------

struct Folk {
    std::vector<int> cloth;
    std::vector<int> skin;
    int hair{};
};
Folk folk(Work &work);
void person(Mesh &mesh, const Frame &f, const Folk &look, Random &random, bool cheering = false,
            float scale = 1.F);
Paint corrugated(V color, float step = .035F, float rust = .3F);
// A shipping container, 0.62 by 0.24 by 0.25 at scale 1; x along it.
void container(Mesh &mesh, const Frame &f, int side, int frame_, float scale = 1.F);
void crate(Mesh &mesh, const Frame &f, float size, int wood, int edge);
void barrel(Mesh &mesh, const Frame &f, float height, int body, int band);
void cone(Mesh &mesh, const Frame &f, int orange, int white, float height = .11F);
void hay_bale(Mesh &mesh, const Frame &f, int straw, V size = {.3F, .15F, .14F});
void flag(Mesh &mesh, const Frame &f, int pole, int cloth, float height, P2 size = {.26F, .16F});

} // namespace studio
