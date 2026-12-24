// What stands in the regions of a league: solids after the sights of the
// original's stages, described by their distance from a point. One unit is
// about a metre; x runs along the road, y up.

enum Sight {
    suspension_bridge, arch_bridge, viaduct, brick_bridge, tunnel, gantries, water_tower, shed, lighthouse, palms,
    mission, stone_tower, ruin, cabin, boat, ship, dome, dish
};
struct Landmark {
    Sight what;
    float x, z, turn, size;
    float y{}; // set when the ground is known
};

V turned(V p, float angle) {
    const float c = std::cos(angle), s = std::sin(angle);
    return {c * p.x + s * p.z, p.y, c * p.z - s * p.x};
}

enum Paint { asphalt, red_steel, concrete, pale, dark, tiles, slate, timber, planks, stone, brick, bark, leaf, white, glass, red };
struct Near { // the nearest part so far
    float d{1e9F};
    Paint paint{};
    void add(float other, Paint with) { if (other < d) d = other, paint = with; }
};

float box(V p, V middle, V half) {
    const V q{std::abs(p.x - middle.x) - half.x, std::abs(p.y - middle.y) - half.y, std::abs(p.z - middle.z) - half.z};
    const V out{std::max(q.x, 0.F), std::max(q.y, 0.F), std::max(q.z, 0.F)};
    return std::sqrt(dot(out, out)) + std::min(std::max({q.x, q.y, q.z}), 0.F);
}
float rod(V p, V a, V b, float r) {
    const V along = b - a, from = p - a;
    const V d = from - along * clamp01(dot(from, along) / dot(along, along));
    return std::sqrt(dot(d, d)) - r;
}
// Upright, from one radius to another.
float drum(V p, float x, float z, float low, float high, float r0, float r1) {
    const float r = mix(r0, r1, clamp01((p.y - low) / (high - low))), slope = (r0 - r1) / (high - low);
    return std::max((std::hypot(p.x - x, p.z - z) - r) / std::sqrt(1.F + slope * slope), std::max(low - p.y, p.y - high));
}
// A roof with its ridge along x.
float gable(V p, V foot, float length, float deep, float high) {
    const float y = p.y - foot.y, z = std::abs(p.z - foot.z);
    return std::max({std::abs(p.x - foot.x) - length, (z * high + y * deep - high * deep) / std::hypot(high, deep), -y});
}
float repeat(float v, float step) { return v - step * std::round(v / step); }

// Reach from the middle, for a quick test of a ray, and half the length and
// depth of the ground it needs.
struct Extent { float reach, high, along, across; };
Extent extent(Sight what) {
    switch (what) {
    case suspension_bridge: return {21.F, 5.F, 19.F, 3.F};
    case arch_bridge: return {17.F, 0.F, 15.F, 3.F};
    case viaduct: return {17.F, 0.F, 16.F, 3.F};
    case brick_bridge: return {16.F, 0.F, 15.F, 3.F};
    case tunnel: return {10.F, 2.F, 9.F, 4.F};
    case gantries: return {12.F, 2.F, 11.F, 4.F};
    case water_tower: return {8.F, 6.F, 3.5F, 3.5F};
    case shed: return {5.F, 1.5F, 3.F, 2.5F};
    case lighthouse: return {9.F, 6.F, 3.F, 3.F};
    case palms: return {9.F, 4.F, 6.F, 3.F};
    case mission: return {12.F, 4.F, 10.F, 5.F};
    case stone_tower: case ruin: return {8.F, 5.F, 2.5F, 2.5F};
    case cabin: return {6.F, 2.F, 4.F, 3.5F};
    case boat: return {4.F, 1.F, 0.F, 0.F};
    case ship: return {10.F, 2.F, 8.F, 4.F};
    case dome: return {9.F, 3.F, 7.F, 5.F};
    case dish: return {8.F, 4.F, 3.F, 3.F};
    }
    return {};
}
bool bridges(Sight what) { return what <= brick_bridge; }
// Those that the road runs over or through.
bool carried(Sight what) { return what <= gantries; }
// Of a bridge's deck over the water.
float clearance(Sight what) { return what == arch_bridge ? 6.F : what == viaduct ? 5.F : what == brick_bridge ? 3.2F : what == suspension_bridge ? 3.6F : 0.F; }

void palm(Near &n, V p, float x, float z, float high, float lean) {
    const V top{x + lean, high, z};
    n.add(rod(p, {x, -0.5F, z}, {x + 0.35F * lean, 0.55F * high, z}, 0.16F), bark);
    n.add(rod(p, {x + 0.35F * lean, 0.55F * high, z}, top, 0.14F), bark);
    for (int k = 0; k < 7; ++k) {
        const float a = 0.9F * static_cast<float>(k) + x;
        const V bend = top + V{1.1F * std::cos(a), 0.45F, 1.1F * std::sin(a)};
        n.add(rod(p, top, bend, 0.20F), leaf);
        n.add(rod(p, bend, top + V{2.3F * std::cos(a), -0.5F, 2.3F * std::sin(a)}, 0.17F), leaf);
    }
}

Near solid(Sight what, V p) {
    Near n;
    const float side = std::abs(p.z);
    const auto deck = [&](float half, float y) {
        n.add(box(p, {0, y, 0}, {half, 0.25F, 1.9F}), asphalt);
    };
    switch (what) {
    case suspension_bridge: {
        deck(20.F, 0.F);
        n.add(box({p.x, p.y, side}, {0, 0.35F, 2.F}, {19.F, 0.35F, 0.12F}), red_steel);
        n.add(rod({std::abs(p.x), p.y, side}, {8.5F, -5.F, 2.3F}, {8.5F, 10.5F, 2.3F}, 0.42F), red_steel);
        n.add(rod({std::abs(p.x), p.y, p.z}, {8.5F, 8.8F, -2.3F}, {8.5F, 8.8F, 2.3F}, 0.28F), red_steel);
        const float x = std::abs(p.x);
        const bool middle = x < 8.5F;
        const float cable = middle ? 1.4F + 9.F * (x / 8.5F) * (x / 8.5F) : 10.4F - 9.6F * (x - 8.5F) / 10.F;
        const float slope = middle ? 18.F * x / 72.25F : 0.96F;
        if (x < 18.5F) {
            n.add(std::hypot((p.y - cable) / std::sqrt(1.F + slope * slope), side - 2.3F) - 0.22F, red_steel);
            const float hang = std::hypot(repeat(p.x, 1.7F), side - 2.3F) - 0.09F;
            n.add(std::max({hang, p.y - cable, -p.y}), red_steel);
        }
        break;
    }
    case arch_bridge: {
        deck(16.F, 0.F);
        n.add(box({p.x, p.y, side}, {0, 0.45F, 1.95F}, {16.F, 0.40F, 0.12F}), pale);
        const float x = std::abs(p.x), arch = -0.9F - 6.2F * (x / 10.F) * (x / 10.F);
        if (x < 11.F) {
            const float slope = 0.124F * x;
            n.add(std::max(std::abs(p.y - arch) / std::sqrt(1.F + slope * slope) - 0.5F, side - 1.6F), pale);
            n.add(std::max({std::hypot(repeat(p.x, 2.6F), side - 1.3F) - 0.28F, arch - p.y, p.y}), pale);
        }
        break;
    }
    case viaduct:
        deck(17.F, 0.F);
        n.add(box({p.x, p.y, side}, {0, 0.4F, 1.95F}, {17.F, 0.4F, 0.12F}), concrete);
        n.add(box(p, {0, -0.7F, 0}, {17.F, 0.45F, 1.4F}), concrete);
        n.add(std::max({std::hypot(repeat(p.x + 3.2F, 6.4F), side - 1.F) - 0.5F, p.y, std::abs(p.x) - 14.F}), concrete);
        break;
    case brick_bridge: {
        deck(15.5F, 0.F);
        const float wall = box(p, {0, -2.2F, 0}, {15.5F, 3.1F, 2.1F});
        const float hole = std::hypot(repeat(p.x + 2.6F, 5.2F), std::max(0.F, p.y + 3.F)) - 2.1F;
        const float road = box(p, {0, 1.F, 0}, {16.F, 0.9F, 1.7F});
        n.add(std::max({wall, std::abs(p.x) < 10.6F ? -hole : -1.F, -road}), brick);
        break;
    }
    case tunnel: {
        const float r = std::hypot(p.y * 1.12F, p.z);
        n.add(std::max({std::abs(r - 3.6F) - 0.28F, std::abs(p.x) - 8.F, -p.y - 0.5F}), concrete);
        n.add(std::max({std::abs(r - 3.8F) - 0.26F, std::abs(repeat(p.x, 2.6F)) - 0.22F, std::abs(p.x) - 8.2F, -p.y - 0.5F}), pale);
        break;
    }
    case gantries: {
        const float r = std::hypot(p.y * 0.95F, p.z);
        n.add(std::max(std::hypot(std::abs(r - 3.6F), repeat(p.x, 3.F)) - 0.30F, std::abs(p.x) - 10.F), pale);
        break;
    }
    case water_tower: {
        for (const float x : {-1.F, 1.F}) n.add(rod({p.x, p.y, side}, {1.9F * x, -0.5F, 1.9F}, {1.2F * x, 7.F, 1.2F}, 0.22F), timber);
        for (const float y : {2.3F, 4.8F}) {
            const float w = mix(1.9F, 1.2F, y / 7.F);
            n.add(rod({std::abs(p.x), p.y, side}, {0, y, w}, {w, y, w}, 0.13F), timber);
            n.add(rod({std::abs(p.x), p.y, side}, {w, y, 0}, {w, y, w}, 0.13F), timber);
        }
        n.add(drum(p, 0, 0, 7.F, 10.4F, 2.2F, 2.3F), planks);
        n.add(drum(p, 0, 0, 10.4F, 11.9F, 2.6F, 0.1F), timber);
        break;
    }
    case shed:
        n.add(box(p, {0, 1.F, 0}, {2.3F, 1.2F, 1.6F}), planks);
        n.add(gable(p, {0, 2.F, 0}, 2.7F, 2.1F, 1.5F), timber);
        break;
    case lighthouse:
        n.add(drum(p, 0, 0, -2.F, 1.3F, 3.F, 1.7F), stone);
        n.add(drum(p, 0, 0, 1.F, 9.F, 1.15F, 0.85F), white);
        n.add(drum(p, 0, 0, 5.2F, 6.6F, 1.05F, 0.99F), red);
        n.add(drum(p, 0, 0, 9.F, 9.5F, 1.75F, 1.75F), dark);
        n.add(drum(p, 0, 0, 9.5F, 11.F, 0.8F, 0.8F), glass);
        n.add(drum(p, 0, 0, 11.F, 12.4F, 1.35F, 0.05F), red);
        break;
    case palms:
        palm(n, p, -4.5F, 0.6F, 5.4F, -0.9F);
        palm(n, p, -1.F, -1.F, 6.6F, 0.6F);
        palm(n, p, 2.4F, 1.2F, 5.F, 1.F);
        palm(n, p, 5.F, -0.6F, 6.F, 0.4F);
        break;
    case mission: {
        // The bell wall, the hall behind a gate, and the house with red tiles.
        n.add(box(p, {-3.4F, 2.F, 0.6F}, {4.6F, 2.4F, 3.6F}), pale);
        const float door = std::max(std::hypot(p.x + 0.4F, std::max(0.F, p.y - 2.F)) - 1.1F, std::abs(p.z + 3.4F) - 1.F);
        n.add(std::max(box(p, {-0.4F, 2.5F, -3.2F}, {1.9F, 3.F, 0.6F}), -door), pale);
        n.add(box(p, {-0.4F, 1.5F, -2.95F}, {1.2F, 2.F, 0.1F}), dark);
        n.add(box(p, {-6.6F, 5.2F, -2.4F}, {1.6F, 1.6F, 0.7F}), pale);
        n.add(box(p, {-6.6F, 7.2F, -2.4F}, {1.F, 1.4F, 0.6F}), pale);
        n.add(box(p, {-6.6F, 7.2F, -2.5F}, {0.4F, 0.8F, 0.7F}), dark);
        n.add(drum(p, -2.6F, 1.4F, 4.3F, 6.2F, 3.4F, 0.2F), slate);
        n.add(box(p, {5.F, 1.8F, 0.2F}, {3.6F, 2.3F, 2.4F}), pale);
        n.add(gable(p, {5.F, 4.F, 0.2F}, 4.F, 3.F, 1.9F), tiles);
        for (const float x : {3.2F, 5.F, 6.8F}) n.add(box(p, {x, 2.2F, -2.2F}, {0.4F, 0.6F, 0.08F}), dark);
        break;
    }
    case stone_tower:
    case ruin: {
        const float a = std::atan2(p.z, p.x);
        n.add(drum(p, 0, 0, -1.F, 8.F, 1.75F, 1.5F), stone);
        const float ragged = 9.F + 0.55F * std::copysign(1.F, std::sin(5.F * a)) + (what == ruin ? 0.9F * std::sin(a + 1.F) : 0.F);
        n.add(std::max({std::abs(std::hypot(p.x, p.z) - 1.65F) - 0.32F, 7.6F - p.y, p.y - ragged}) * 0.7F, stone);
        if (what == stone_tower) n.add(drum(p, 0, 0, 8.6F, 12.F, 1.45F, 0.05F), slate);
        n.add(box({p.x, p.y, p.z}, {0.3F, 5.F, -1.6F}, {0.25F, 0.7F, 0.25F}), dark);
        break;
    }
    case cabin:
        n.add(box(p, {0, 1.2F, 0}, {3.F, 1.4F, 2.3F}), planks);
        n.add(gable(p, {0, 2.3F, -0.3F}, 3.7F, 3.3F, 2.5F), timber);
        n.add(box(p, {2.F, 4.4F, 1.F}, {0.4F, 1.2F, 0.4F}), stone);
        n.add(box(p, {-1.2F, 1.1F, -2.3F}, {0.5F, 1.F, 0.08F}), dark);
        n.add(box(p, {1.1F, 1.4F, -2.3F}, {0.6F, 0.5F, 0.08F}), dark);
        break;
    case boat: {
        const float x = p.x / 3.F;
        n.add(std::max(box(p, {0, 0.25F, 0}, {3.F, 0.55F, 1.F * std::max(0.05F, 1.F - x * x * x * x)}), -1.F) * 0.7F, red);
        n.add(box(p, {-0.5F, 1.1F, 0}, {1.F, 0.5F, 0.6F}), white);
        break;
    }
    case ship: {
        // A lander with a lattice back, four white pods and red engines.
        n.add(box(p, {0, 2.1F, 0}, {4.6F, 0.55F, 0.85F}), white);
        for (const float y : {3.4F, 2.7F}) n.add(rod({p.x, p.y, side}, {-4.4F, y, 0.7F}, {4.4F, y, 0.7F}, 0.13F), pale);
        n.add(std::max(rod({repeat(p.x, 1.1F), p.y, side}, {-0.5F, 2.7F, 0.7F}, {0.5F, 3.4F, 0.7F}, 0.11F), std::abs(p.x) - 4.3F) * 0.8F, pale);
        n.add(std::max(rod({repeat(p.x, 1.1F), p.y, p.z}, {0, 3.4F, -0.7F}, {0, 3.4F, 0.7F}, 0.11F), std::abs(p.x) - 4.3F) * 0.8F, pale);
        for (const float x : {-3.4F, 3.F}) {
            const V d{p.x - x, p.y - 1.6F, side - 1.7F};
            n.add(std::sqrt(dot(d, d)) - 1.05F, white);
            n.add(rod({p.x, p.y, side}, {x, 1.4F, 1.9F}, {x, -0.3F, 2.2F}, 0.2F), dark);
        }
        const float nose = clamp01((p.x - 4.4F) / 3.F);
        n.add(std::max({std::hypot((p.y - 2.3F + 0.5F * nose), p.z) - mix(1.35F, 0.1F, nose), 4.2F - p.x, p.x - 7.4F}) * 0.8F, white);
        for (const float y : {1.7F, 3.F}) {
            n.add(std::max(std::hypot(p.y - y, side - 0.75F) - 0.5F, std::abs(p.x + 4.9F) - 0.6F), red);
            n.add(std::max(std::hypot(p.y - y, side - 0.75F) - 0.62F, std::abs(p.x + 6.F) - 0.5F), dark);
        }
        break;
    }
    case dome: {
        const V d{p.x + 2.F, p.y * 1.15F, p.z};
        n.add(std::sqrt(dot(d, d)) - 4.F, white);
        n.add(std::max(std::sqrt(dot(d, d)) - 4.12F, std::abs(p.y - 1.5F) - 0.35F), glass);
        n.add(std::max({std::hypot(p.y - 0.2F, p.z) - 1.2F, p.x - 5.F, -p.x}), pale);
        const V e{p.x - 5.4F, p.y * 1.15F, p.z};
        n.add(std::sqrt(dot(e, e)) - 2.2F, white);
        n.add(rod(p, {5.4F, 1.F, 0}, {5.4F, 6.F, 0}, 0.13F), red);
        break;
    }
    case dish: {
        n.add(drum(p, 0, 0, -0.5F, 4.6F, 1.6F, 0.5F), pale);
        const V axis = unit({0.45F, 0.75F, -0.48F}), from = p - V{0, 5.F, 0};
        const float up = dot(from, axis);
        const V flat = from - axis * up;
        const float r = std::sqrt(dot(flat, flat));
        n.add(std::max(std::abs(up - 0.085F * r * r) - 0.18F, r - 4.4F) * 0.75F, white);
        n.add(rod(p, V{0, 5.F, 0}, V{0, 5.F, 0} + axis * 3.4F, 0.14F), red);
        break;
    }
    }
    return n;
}

V paint_of(Paint paint, V p) {
    const float speck = fbm(p.x * 1.9F + 3.F * p.y, p.z * 1.9F + 2.F * p.y, 3, 821);
    const auto tint = [&](V a, V b, float amount = 0.7F) { return mix(a, b, clamp01(0.5F + amount * speck)); };
    switch (paint) {
    case asphalt: return std::abs(std::abs(p.z) - 1.55F) < 0.12F ? rgb(214, 214, 208) : tint(rgb(70, 71, 76), rgb(92, 93, 98));
    case red_steel: return tint(rgb(150, 48, 22), rgb(206, 82, 40));
    case concrete: return tint(rgb(126, 126, 112), rgb(164, 164, 148));
    case pale: return tint(rgb(178, 176, 160), rgb(216, 212, 196));
    case dark: return rgb(34, 30, 28);
    case tiles: return mix(rgb(218, 92, 34), rgb(150, 54, 22), 0.6F * smooth(-0.2F, 0.6F, std::sin(p.x * 9.F)));
    case slate: return tint(rgb(92, 62, 50), rgb(140, 100, 80));
    case timber: return tint(rgb(104, 72, 46), rgb(152, 108, 68));
    case planks: return mix(rgb(182, 130, 80), rgb(116, 78, 48), smooth(0.2F, 0.9F, std::sin(p.y * 11.F)));
    case stone: {
        const float course = std::sin(p.y * 7.F) * 0.3F + 0.5F * fbm(std::atan2(p.z, p.x) * 4.F, p.y * 2.4F, 3, 823);
        return mix(rgb(84, 80, 74), rgb(168, 160, 146), clamp01(0.5F + course));
    }
    case brick: return mix(rgb(186, 84, 52), rgb(128, 50, 32), clamp01(0.35F + 0.6F * speck + 0.25F * std::sin(p.y * 12.F)));
    case bark: return rgb(96, 74, 48);
    case leaf: return tint(rgb(30, 82, 26), rgb(74, 128, 44));
    case white: return tint(rgb(214, 214, 210), rgb(240, 240, 236));
    case glass: return rgb(60, 92, 120);
    case red: return tint(rgb(176, 30, 20), rgb(214, 48, 30));
    }
    return {};
}

// Distance along a ray to a landmark, or -1.
float strike(const Landmark &mark, V from, V dir, float limit) {
    const auto around = extent(mark.what);
    const V local = turned(from - V{mark.x, mark.y, mark.z}, mark.turn) * (1.F / mark.size), way = turned(dir, mark.turn);
    const V off = local - V{0, around.high, 0};
    const float b = dot(off, way), c = dot(off, off) - around.reach * around.reach, inside = b * b - c;
    if (inside < 0.F) return -1.F;
    const float root = std::sqrt(inside), end = std::min(-b + root, limit / mark.size);
    for (float t = std::max(0.F, -b - root); t < end;) {
        const float d = solid(mark.what, local + way * t).d;
        if (d < 0.012F) return t * mark.size;
        t += std::max(0.02F, 0.85F * d);
    }
    return -1.F;
}

// The colour of a landmark where a ray has met it, and which way it faces.
V surface(const Landmark &mark, V at, V &normal) {
    const V p = turned(at - V{mark.x, mark.y, mark.z}, mark.turn) * (1.F / mark.size);
    const float e = 0.03F;
    const auto d = [&](V q) { return solid(mark.what, q).d; };
    const V n{d(p + V{e, 0, 0}) - d(p - V{e, 0, 0}), d(p + V{0, e, 0}) - d(p - V{0, e, 0}), d(p + V{0, 0, e}) - d(p - V{0, 0, e})};
    normal = turned(dot(n, n) > 0.F ? unit(n) : V{0, 1, 0}, -mark.turn);
    return paint_of(solid(mark.what, p).paint, p);
}
