// Asset-free regression for the deterministic simulation math (MCR-18).
// Reference values: mpmath at 300 bits (build recipe in
// analysis/evidence/MCR-18-DETERMINISM.md), correctly rounded to the
// result type; x87 columns reduce with the 66-bit pi/2 first.
#include "mcr/simulation/deterministic_math.hpp"

#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <thread>

namespace dmath = mcr::simulation::dmath;
using mcr::simulation::Extended;

namespace {

int failures = 0;

void expect_bits(double got, double want, const char *what, int row) {
    if (std::bit_cast<std::uint64_t>(got) != std::bit_cast<std::uint64_t>(want)) {
        std::fprintf(stderr, "row %d %s: got %a want %a\n", row, what, got, want);
        ++failures;
    }
}

// x, y, sin, cos, tan(x*0.09), atan, atan2(y,x), hypot, pow(|x|/2+1/4, 1.1),
// sinf, cosf, atan2f, x87 sin (hi, lo), x87 cos (hi, lo), atan2 ext (hi, lo)
constexpr double vectors[][18]{
    {0x1.0000000000000p-1, -0x1.31491f184116cp+2, 0x1.eaee8744b05f0p-2, 0x1.c1528065b7d50p-1, 0x1.70e397b6bd410p-5, 0x1.dac670561bb4fp-2, -0x1.77633a311be19p+0, 0x1.32f54a6fadb87p+2, 0x1.ddb680117ab12p-2, 0x1.eaee880000000p-2, 0x1.c152800000000p-1, -0x1.77633a0000000p+0, 0x1.eaee8744b05f0p-2, -0x1.7800000000000p-58, 0x1.c1528065b7d50p-1, -0x1.8900000000000p-55, -0x1.77633a311be19p+0, 0x1.2c00000000000p-55},
    {0x1.0000000000000p+0, 0x1.6bbc2de44a6fcp+1, 0x1.aed548f090ceep-1, 0x1.14a280fb5068cp-1, 0x1.71a378e546231p-4, 0x1.921fb54442d18p-1, 0x1.3b804334372cdp+0, 0x1.81998c6cf3280p+1, 0x1.751c42f3edffbp-1, 0x1.aed5480000000p-1, 0x1.14a2800000000p-1, 0x1.3b80440000000p+0, 0x1.aed548f090ceep-1, 0x1.0800000000000p-59, 0x1.14a280fb5068cp-1, -0x1.b700000000000p-55, 0x1.3b804334372cdp+0, -0x1.d200000000000p-56},
    {-0x1.0000000000000p+1, 0x1.7e354ee0c7eb0p+2, -0x1.d18f6ead1b446p-1, -0x1.aa22657537205p-2, -0x1.74ac70c0c4f74p-3, -0x1.1b6e192ebbe44p+0, 0x1.e4da13dd65045p+0, 0x1.931276869370bp+2, 0x1.47388a2d6c6bcp+0, -0x1.d18f6e0000000p-1, -0x1.aa22660000000p-2, 0x1.e4da140000000p+0, -0x1.d18f6ead1b446p-1, 0x1.0300000000000p-56, -0x1.aa22657537205p-2, 0x1.6f00000000000p-56, 0x1.e4da13dd65045p+0, -0x1.ff00000000000p-55},
    {0x1.8000000000000p+1, 0x1.57d8653f306f8p+2, 0x1.210386db6d55bp-3, -0x1.fae04be85e5d2p-1, 0x1.1b667c19f0d33p-2, 0x1.3fc176b7a8560p+0, 0x1.0fc0b0f511fdcp+0, 0x1.89d1b9220b65dp+2, 0x1.d9c91a5d7ff1ep+0, 0x1.2103860000000p-3, -0x1.fae04c0000000p-1, 0x1.0fc0b20000000p+0, 0x1.210386db6d55bp-3, 0x1.3c80000000000p-57, -0x1.fae04be85e5d2p-1, -0x1.8400000000000p-55, 0x1.0fc0b0f511fdcp+0, -0x1.3980000000000p-54},
    {0x1.8000000000000p+2, -0x1.22b7aea450984p+2, -0x1.1e1f18ab0a2c0p-2, 0x1.eb9b7097822f5p-1, 0x1.32e8708779164p-1, 0x1.67d8863bc99bdp+0, -0x1.4bc89cc58e8e6p-1, 0x1.e1a2aa571fae1p+2, 0x1.d409e1582bad9p+1, -0x1.1e1f180000000p-2, 0x1.eb9b700000000p-1, -0x1.4bc89c0000000p-1, -0x1.1e1f18ab0a2c0p-2, -0x1.d300000000000p-57, 0x1.eb9b7097822f5p-1, 0x1.eb80000000000p-55, -0x1.4bc89cc58e8e6p-1, -0x1.1200000000000p-55},
    {0x1.921fb54442d18p+0, -0x1.9bc064bc293bcp+1, 0x1.0000000000000p+0, 0x1.1a62633145c07p-54, 0x1.23793b6d67cb0p-3, 0x1.00fe987ed02ffp+0, -0x1.1dd5e96c3b2d6p+0, 0x1.ca3839927bed6p+1, 0x1.09fc4f0cc8e77p+0, 0x1.0000000000000p+0, -0x1.777a5c0000000p-25, -0x1.1dd5ea0000000p+0, 0x1.0000000000000p+0, 0x0.0p+0, 0x1.1a60000000000p-54, 0x0.0p+0, -0x1.1dd5e96c3b2d6p+0, -0x1.4e00000000000p-54},
    {-0x1.921fb54442d18p+1, -0x1.f92d5a5420f9cp+2, -0x1.1a62633145c07p-53, -0x1.0000000000000p+0, -0x1.297fdf5117d12p-2, -0x1.433b8a322ddd3p+0, -0x1.f317a97eee4a4p+0, 0x1.0fdbf976840bep+3, 0x1.eee9527d3ff7ap+0, 0x1.777a5c0000000p-24, -0x1.0000000000000p+0, -0x1.f317aa0000000p+0, -0x1.1a60000000000p-53, 0x0.0p+0, -0x1.0000000000000p+0, 0x0.0p+0, -0x1.f317a97eee4a4p+0, -0x1.7100000000000p-54},
    {0x1.2d97c7f3321d2p+2, 0x1.e7189133e3f74p+2, -0x1.0000000000000p+0, -0x1.a79394c9e8a0ap-53, 0x1.ce5a8df525425p-2, 0x1.5c97d37d98aa4p+0, 0x1.04330a011314fp+0, 0x1.1e73e89fabbf6p+3, 0x1.6f20c2b64dff0p+1, -0x1.0000000000000p+0, 0x1.99bc5c0000000p-27, 0x1.04330a0000000p+0, -0x1.0000000000000p+0, 0x0.0p+0, -0x1.a790000000000p-53, 0x0.0p+0, 0x1.04330a011314fp+0, 0x1.f400000000000p-57},
    {0x1.12e0be826d695p-30, -0x1.1e44d61d35d56p+2, 0x1.12e0be826d695p-30, 0x1.0000000000000p+0, 0x1.8bd2fdda89128p-34, 0x1.12e0be826d695p-30, -0x1.921fb5434d014p+0, 0x1.1e44d61d35d56p+2, 0x1.bdb8cdbe31aa0p-3, 0x1.12e0be0000000p-30, 0x1.0000000000000p+0, -0x1.921fb60000000p+0, 0x1.12e0be826d695p-30, -0x1.0000000000000p-92, 0x1.0000000000000p+0, -0x1.2000000000000p-61, -0x1.921fb5434d014p+0, -0x1.8700000000000p-54},
    {0x1.128f08c1eca5cp+1, 0x1.d11c0a67eadfcp+1, 0x1.ade40cbf047cep-1, -0x1.1618ce25a8101p-1, 0x1.9059b29c9f522p-3, 0x1.2271e3436cad8p+0, 0x1.099bb997cb06dp+0, 0x1.0e0cf6271306fp+2, 0x1.5c27d7263fa53p+0, 0x1.ade40e0000000p-1, -0x1.1618cc0000000p-1, 0x1.099bba0000000p+0, 0x1.ade40cbf047cep-1, -0x1.6f80000000000p-55, -0x1.1618ce25a8101p-1, -0x1.ff80000000000p-55, 0x1.099bb997cb06dp+0, -0x1.d600000000000p-56},
    {0x1.9000000000000p+6, 0x1.3674616237c40p-1, -0x1.03425b78c4db8p-1, 0x1.b981dbf665fdfp-1, -0x1.cf2bd61315c1cp-2, 0x1.8f905eb2def22p+0, 0x1.8d60852ada3b9p-8, 0x1.9001e1e7e8eb7p+6, 0x1.2960e9c0913f0p+6, -0x1.03425c0000000p-1, 0x1.b981dc0000000p-1, 0x1.8d60860000000p-8, -0x1.03425b78c4db8p-1, -0x1.b000000000000p-59, 0x1.b981dbf665fdfp-1, 0x1.9080000000000p-55, 0x1.8d60852ada3b9p-8, 0x1.2600000000000p-64},
    {-0x1.34a456d5cfaadp+10, 0x1.7ed299257b730p+0, -0x1.3fa00084ee3ddp-4, -0x1.fe7053dc31387p-1, -0x1.222d2ccf38265p+1, -0x1.91ea9fb93a10cp+0, 0x1.91f8045c84795p+1, 0x1.34a465ac77f3fp+10, 0x1.258a2bd6bd50bp+10, -0x1.3fd54a0000000p-4, -0x1.fe6fce0000000p-1, 0x1.91f8040000000p+1, -0x1.3fa00084ee3ddp-4, 0x1.4100000000000p-58, -0x1.fe7053dc31387p-1, 0x1.5480000000000p-55, 0x1.91f8045c84795p+1, -0x1.e380000000000p-53},
    {-0x1.466280f047952p+2, 0x1.b609fa2d5c300p-2, 0x1.da102911ea499p-1, 0x1.82d2e0c86f737p-2, -0x1.fa099c40515aep-2, -0x1.608deb8bd18dfp+0, 0x1.876984f6eff12p+1, 0x1.4787eee085fb1p+2, 0x1.8d3fe8a63cb55p+1, 0x1.da102c0000000p-1, 0x1.82d2d20000000p-2, 0x1.8769840000000p+1, 0x1.da102911ea499p-1, -0x1.1600000000000p-57, 0x1.82d2e0c86f737p-2, -0x1.a800000000000p-57, 0x1.876984f6eff12p+1, 0x1.6000000000000p-55},
    {0x1.4a9c1972e63acp+1, 0x1.4d577522816f8p+2, 0x1.0f67a485a9089p-1, -0x1.b22591c16735ap-1, 0x1.e4d7caf852f73p-3, 0x1.338f429c7b883p+0, 0x1.1c4549ac47dd9p+0, 0x1.7414130186402p+2, 0x1.9c0f65be71074p+0, 0x1.0f67a20000000p-1, -0x1.b225920000000p-1, 0x1.1c454a0000000p+0, 0x1.0f67a485a9089p-1, -0x1.6c00000000000p-57, -0x1.b22591c16735ap-1, -0x1.ba00000000000p-57, 0x1.1c4549ac47dd9p+0, -0x1.d600000000000p-55},
    {-0x1.52d25cc2b05f8p+1, 0x1.99505b6ade930p+0, -0x1.e606654c4ca34p-2, -0x1.c2a7655c6df86p-1, -0x1.f15920bee07e7p-3, -0x1.35a7be59af69dp+0, 0x1.4c926ca4d0d6ep+1, 0x1.8bd587241cd5bp+1, 0x1.a580a575e3ebbp+0, -0x1.e6066a0000000p-2, -0x1.c2a7640000000p-1, 0x1.4c926c0000000p+1, -0x1.e606654c4ca34p-2, -0x1.7d00000000000p-57, -0x1.c2a7655c6df86p-1, -0x1.5980000000000p-55, 0x1.4c926ca4d0d6ep+1, -0x1.3700000000000p-53},
    {-0x1.354f520627b86p+2, -0x1.9311b872b9f60p+1, 0x1.fc48552758c74p-1, 0x1.ecb05f135d6acp-4, -0x1.dbcc49f37f2f0p-2, -0x1.5de432c9c1d87p+0, -0x1.4835157d7363ep+1, 0x1.712c5071a734ep+2, 0x1.787b0e3518a7cp+1, 0x1.fc48560000000p-1, 0x1.ecb05e0000000p-4, -0x1.4835160000000p+1, 0x1.fc48552758c74p-1, 0x1.a500000000000p-55, 0x1.ecb05f135d6acp-4, 0x1.b900000000000p-59, -0x1.4835157d7363ep+1, 0x1.d600000000000p-54},
    {-0x1.578fb5f2f1680p-3, -0x1.8a69f35bfd7bep+2, -0x1.55f3c61b3cfb4p-3, 0x1.f8d008870c3bep-1, -0x1.eec41668bf233p-7, -0x1.5464555f86387p-3, -0x1.9917371c18890p+0, 0x1.8a8f5a13fa4fdp+2, 0x1.325e973cb4bc4p-2, -0x1.55f3c60000000p-3, 0x1.f8d0080000000p-1, -0x1.9917380000000p+0, -0x1.55f3c61b3cfb4p-3, -0x1.b600000000000p-58, 0x1.f8d008870c3bep-1, 0x1.0300000000000p-55, -0x1.9917371c18890p+0, -0x1.3480000000000p-54},
    {-0x1.86f17a2513700p-4, -0x1.7232a374f3760p-2, -0x1.865997d2b4cd0p-4, 0x1.fdab6f5998f3bp-1, -0x1.197c6f9b91cf5p-7, -0x1.85c33891a8cc4p-4, -0x1.d433df979c33cp+0, 0x1.7ee1d19c8ca1ep-2, 0x1.0e148db885e41p-2, -0x1.8659980000000p-4, 0x1.fdab700000000p-1, -0x1.d433e00000000p+0, -0x1.865997d2b4cd0p-4, 0x1.2200000000000p-60, 0x1.fdab6f5998f3bp-1, 0x1.c800000000000p-55, -0x1.d433df979c33cp+0, 0x1.4700000000000p-54},
    {-0x1.4b681da2df480p-2, 0x1.b11ab14018cbep+2, -0x1.45a6cafbfdf5bp-2, 0x1.e56b4ea610fd5p-1, -0x1.dd5c541f388d0p-6, -0x1.408344f3a9459p-2, 0x1.9e5b8969a3907p+0, 0x1.b1996a14c9a26p+2, 0x1.81e7141eced76p-2, -0x1.45a6cc0000000p-2, 0x1.e56b4e0000000p-1, 0x1.9e5b8a0000000p+0, -0x1.45a6cafbfdf5bp-2, -0x1.6800000000000p-59, 0x1.e56b4ea610fd5p-1, -0x1.8c80000000000p-55, 0x1.9e5b8969a3907p+0, 0x1.7f00000000000p-55},
    {-0x1.5559fc73dd8f0p-1, -0x1.6b5016c081fd0p+2, -0x1.3c9e9f9491389p-1, 0x1.925cf01525a84p-1, -0x1.ec230e92442e8p-5, -0x1.2d11e5fbeca8dp-1, -0x1.b00d6cc12d7a9p+0, 0x1.6dcf53d763902p+2, 0x1.1b01170cfa8d5p-1, -0x1.3c9ea00000000p-1, 0x1.925cf00000000p-1, -0x1.b00d6c0000000p+0, -0x1.3c9e9f9491389p-1, 0x1.2000000000000p-57, 0x1.925cf01525a84p-1, 0x1.f480000000000p-55, -0x1.b00d6cc12d7a9p+0, 0x1.1780000000000p-54},
    {-0x1.e23defcdcb370p+1, 0x1.78b25dcb494c0p+1, 0x1.2bf3e4f95c502p-1, -0x1.9eefc4156d705p-1, -0x1.6929aa9876addp-2, -0x1.4fb4bf066ef01p+0, 0x1.3d3e2f04c8032p+1, 0x1.31f6fa32bd13cp+2, 0x1.269ffe29240d4p+1, 0x1.2bf3e60000000p-1, -0x1.9eefc40000000p-1, 0x1.3d3e300000000p+1, 0x1.2bf3e4f95c502p-1, 0x1.c680000000000p-55, -0x1.9eefc4156d705p-1, 0x1.0700000000000p-56, 0x1.3d3e2f04c8032p+1, -0x1.7700000000000p-53},
    {-0x1.f8373719cbd40p+1, 0x1.0c846ccb14a2cp+1, 0x1.6e6d2a21759e8p-1, -0x1.6598da9c001dfp-1, -0x1.7b0d0384f18d6p-2, -0x1.527af04f5782cp+0, 0x1.537ceae04fcb4p+1, 0x1.1da0f1ace7707p+2, 0x1.33b020377112ep+1, 0x1.6e6d2c0000000p-1, -0x1.6598d80000000p-1, 0x1.537cec0000000p+1, 0x1.6e6d2a21759e8p-1, 0x1.4400000000000p-57, -0x1.6598da9c001dfp-1, 0x1.c480000000000p-55, 0x1.537ceae04fcb4p+1, -0x1.4480000000000p-53},
    {0x1.88f86f1e353f0p+1, -0x1.5be47367b307cp+2, 0x1.24a8e001c3f64p-4, -0x1.feb100b9cec55p-1, 0x1.225db2d121433p-2, 0x1.4183493b0c265p+0, -0x1.0e81fd5957a6bp+0, 0x1.8f8b4fa459465p+2, 0x1.e43b3b916249cp+0, 0x1.24a8c40000000p-4, -0x1.feb1000000000p-1, -0x1.0e81fe0000000p+0, 0x1.24a8e001c3f64p-4, -0x1.7500000000000p-58, -0x1.feb100b9cec55p-1, 0x1.6800000000000p-55, -0x1.0e81fd5957a6bp+0, 0x1.0f00000000000p-54},
    {-0x1.678cf97a57448p+1, -0x1.2c32b8ad26f84p+2, -0x1.4e572d782d257p-2, -0x1.e3f0afde2ef58p-1, -0x1.08894fa1bc0e9p-2, -0x1.3a91bf68011c3p+0, -0x1.0e20bbd68232cp+1, 0x1.5de95b2460cebp+2, 0x1.bd6c19e6748a9p+0, -0x1.4e572a0000000p-2, -0x1.e3f0b00000000p-1, -0x1.0e20bc0000000p+1, -0x1.4e572d782d257p-2, 0x1.a200000000000p-57, -0x1.e3f0afde2ef58p-1, -0x1.b480000000000p-55, -0x1.0e20bbd68232cp+1, 0x1.2000000000000p-59},
    {0x1.660853c32f950p+1, 0x1.7d6e9fce7fa34p+1, 0x1.59cbdee9863bfp-2, -0x1.e1ec679f8fe9cp-1, 0x1.075ee46962e6cp-2, 0x1.3a39fd0173304p+0, 0x1.a251f6892e7bfp-1, 0x1.0592337fd111dp+2, 0x1.bbaa97f7e5553p+0, 0x1.59cbde0000000p-2, -0x1.e1ec680000000p-1, 0x1.a251f60000000p-1, 0x1.59cbdee9863bfp-2, 0x1.3400000000000p-56, -0x1.e1ec679f8fe9cp-1, 0x1.b080000000000p-55, 0x1.a251f6892e7bfp-1, 0x1.ce00000000000p-55},
    {0x1.2610fe9650836p+2, -0x1.021979bcbd4b8p+0, -0x1.fc76aba3e2503p-1, -0x1.e0964b54ae14fp-4, 0x1.c15e194aa06c5p-2, 0x1.5b4398213ae5fp+0, -0x1.ba5e0ee08f80ap-3, 0x1.2d0ff1cfb3e64p+2, 0x1.6606e19db04a6p+1, -0x1.fc76ac0000000p-1, -0x1.e096700000000p-4, -0x1.ba5e100000000p-3, -0x1.fc76aba3e2503p-1, 0x1.cf00000000000p-56, -0x1.e0964b54ae14fp-4, 0x1.2f80000000000p-58, -0x1.ba5e0ee08f80ap-3, -0x1.1000000000000p-58},
    {0x1.76ba6dfbcb77ap+2, -0x1.7ce3d0f919240p+0, -0x1.a910e33248ffep-2, 0x1.d1cdec9709e02p-1, 0x1.29e74b4a0e164p-1, 0x1.66d1c0117d28ap+0, -0x1.fda1d890b2169p-3, 0x1.82a334bb86c55p+2, 0x1.c893a3ef9fd98p+1, -0x1.a910e20000000p-2, 0x1.d1cdec0000000p-1, -0x1.fda1d80000000p-3, -0x1.a910e33248ffep-2, -0x1.3980000000000p-56, 0x1.d1cdec9709e02p-1, -0x1.a380000000000p-55, -0x1.fda1d890b2169p-3, 0x1.3800000000000p-59},
    {0x1.c6af6267d17cep+2, -0x1.42188b68fad80p-2, 0x1.76ca2ba673e06p-1, 0x1.5cd26289e6aaap-1, 0x1.7cbad99bae1e4p-1, 0x1.6e5347ad21170p+0, -0x1.6a75edc2cfc80p-5, 0x1.c72169f062528p+2, 0x1.161d056be9f22p+2, 0x1.76ca2a0000000p-1, 0x1.5cd2640000000p-1, -0x1.6a75ee0000000p-5, 0x1.76ca2ba673e06p-1, 0x1.c180000000000p-55, 0x1.5cd26289e6aaap-1, -0x1.d900000000000p-55, -0x1.6a75edc2cfc80p-5, -0x1.6080000000000p-59},
    {-0x1.0fd00fea5d494p+2, -0x1.9859478b3969cp+2, 0x1.c99077b12fa52p-1, -0x1.cb791e7650032p-2, -0x1.9ba81fdd7bd1ap-2, -0x1.56ece26bb160ap+0, -0x1.143c316ae3b0dp+1, 0x1.ea8a9952cee5fp+2, 0x1.4b3dfd284ea9cp+1, 0x1.c990780000000p-1, -0x1.cb791e0000000p-2, -0x1.143c320000000p+1, 0x1.c99077b12fa52p-1, -0x1.2f00000000000p-56, -0x1.cb791e7650032p-2, 0x1.5500000000000p-56, -0x1.143c316ae3b0dp+1, 0x1.7100000000000p-53},
    {-0x1.0ce7dee65f012p+2, 0x1.a30547338452cp+1, 0x1.bea932821adaep-1, -0x1.f48d403437949p-2, -0x1.96cd5615618b4p-2, -0x1.564eec066edb4p+0, 0x1.3d6739553bb80p+1, 0x1.54e36b192d904p+2, 0x1.47c1e62e869c1p+1, 0x1.bea92e0000000p-1, -0x1.f48d4c0000000p-2, 0x1.3d673a0000000p+1, 0x1.bea932821adaep-1, -0x1.f180000000000p-55, -0x1.f48d403437949p-2, -0x1.9000000000000p-60, 0x1.3d6739553bb80p+1, 0x1.cd00000000000p-53},
    {0x1.e0ec4b5d93bf4p+1, 0x1.6a00a884d1270p+0, -0x1.27a94e10ed731p-1, -0x1.a2015662eb623p-1, 0x1.681869898c31bp-2, 0x1.4f88304dd25fap+0, 0x1.709a861ccdb6ep-2, 0x1.00ed9f33ea7b6p+2, 0x1.25d7b147f8da8p+1, -0x1.27a9500000000p-1, -0x1.a201540000000p-1, 0x1.709a860000000p-2, -0x1.27a94e10ed731p-1, 0x1.1800000000000p-55, -0x1.a2015662eb623p-1, 0x1.4180000000000p-55, 0x1.709a861ccdb6ep-2, 0x1.5800000000000p-57},
    {0x1.356cc303f6b10p+0, 0x1.1844236051000p-1, 0x1.decc60ec5f74fp-1, 0x1.6abeef6dc5281p-2, 0x1.bf567440d3a41p-4, 0x1.c25b8bbd0a19cp-1, 0x1.b3744fc3a8e1cp-2, 0x1.53ad85619d318p+0, 0x1.ae97c43166c41p-1, 0x1.decc620000000p-1, 0x1.6abeec0000000p-2, 0x1.b374500000000p-2, 0x1.decc60ec5f74fp-1, 0x1.5e00000000000p-56, 0x1.6abeef6dc5281p-2, -0x1.d280000000000p-56, 0x1.b3744fc3a8e1cp-2, 0x1.2c00000000000p-56},

};

void test_vectors() {
    int row = 0;
    for (const auto &v : vectors) {
        const double x = v[0], y = v[1];
        const auto xf = static_cast<float>(x), yf = static_cast<float>(y);
        expect_bits(dmath::sin(x), v[2], "sin", row);
        expect_bits(dmath::cos(x), v[3], "cos", row);
        expect_bits(dmath::tan(x * 0.09), v[4], "tan", row);
        expect_bits(dmath::atan(x), v[5], "atan", row);
        expect_bits(dmath::atan2(y, x), v[6], "atan2", row);
        expect_bits(dmath::hypot(x, y), v[7], "hypot", row);
        expect_bits(dmath::pow((x < 0 ? -x : x) * 0.5 + 0.25, 1.1), v[8], "pow", row);
        expect_bits(dmath::sin(xf), v[9], "sinf", row);
        expect_bits(dmath::cos(xf), v[10], "cosf", row);
        expect_bits(dmath::atan2(yf, xf), v[11], "atan2f", row);
        const auto s = dmath::round_to_extended(dmath::sin_x87_dd({x, 0.0}));
        const auto c = dmath::round_to_extended(dmath::cos_x87_dd({x, 0.0}));
        const auto a = dmath::round_to_extended(dmath::atan2_dd({y, 0.0}, {x, 0.0}));
        expect_bits(s.hi, v[12], "x87 sin hi", row);
        expect_bits(s.lo, v[13], "x87 sin lo", row);
        expect_bits(c.hi, v[14], "x87 cos hi", row);
        expect_bits(c.lo, v[15], "x87 cos lo", row);
        expect_bits(a.hi, v[16], "atan2l hi", row);
        expect_bits(a.lo, v[17], "atan2l lo", row);
        // Extended overloads in a LAN race: the model itself on every CPU.
        {
            const dmath::PortableTrigonometry shared;
            const auto s80 = dmath::from_extended(dmath::sin(Extended{x}));
            const auto c80 = dmath::from_extended(dmath::cos(Extended{x}));
            const auto a80 = dmath::from_extended(dmath::atan2(Extended{y}, Extended{x}));
            expect_bits(s80.hi, v[12], "shared sin hi", row);
            expect_bits(s80.lo, v[13], "shared sin lo", row);
            expect_bits(c80.hi, v[14], "shared cos hi", row);
            expect_bits(c80.lo, v[15], "shared cos lo", row);
            expect_bits(a80.hi, v[16], "shared atan2 hi", row);
            expect_bits(a80.lo, v[17], "shared atan2 lo", row);
        }
        // Elsewhere x86 executes FSIN, within one 64-bit unit of the model.
        const auto sl = dmath::from_extended(dmath::sin(Extended{x}));
#if MCR_NATIVE_EXTENDED
        const long double model = static_cast<long double>(v[12]) + v[13];
        const long double unit = std::ldexp(1.0L, std::ilogb(model) - 63);
        const long double gap = std::fabs((static_cast<long double>(sl.hi) + sl.lo) - model) / unit;
        if (gap > 1.0L) {
            std::fprintf(stderr, "row %d sinl: %Lg units from the model\n", row, gap);
            ++failures;
        }
#else
        expect_bits(sl.hi, v[12], "extended sin hi", row);
        expect_bits(sl.lo, v[13], "extended sin lo", row);
#endif
        ++row;
    }
}

void test_special_values() {
    expect_bits(dmath::sin(-0.0), -0.0, "sin(-0)", 0);
    expect_bits(dmath::cos(0.0), 1.0, "cos(0)", 0);
    expect_bits(dmath::atan2(-0.0, 1.0), -0.0, "atan2(-0, 1)", 0);
    expect_bits(dmath::atan2(0.0, -1.0), 0x1.921fb54442d18p+1, "atan2(0, -1)", 0);
    expect_bits(dmath::atan2(-1.0, 0.0), -0x1.921fb54442d18p0, "atan2(-1, 0)", 0);
    expect_bits(dmath::atan2(-0.0F, 1.0F), -0.0, "atan2f(-0, 1)", 0);
    expect_bits(static_cast<double>(dmath::atan2(Extended{-0.0}, Extended{1.0})), -0.0, "atan2l(-0, 1)", 0);
    expect_bits(static_cast<double>(dmath::sin(Extended{-0.0})), -0.0, "sinl(-0)", 0);
    expect_bits(dmath::sin(-0.0F), -0.0, "sinf(-0)", 0);
    expect_bits(dmath::hypot(3.0, 4.0), 5.0, "hypot(3, 4)", 0);
    expect_bits(dmath::pow(2.0, 10.0), 1024.0, "pow(2, 10)", 0);
    expect_bits(dmath::pow(0.25, 0.5), 0.5, "pow(1/4, 1/2)", 0);
    if (dmath::sin(1e300) != dmath::sin(1e300) || dmath::cos(1.0 / 0.0) == dmath::cos(1.0 / 0.0)) {
        std::fprintf(stderr, "large or infinite argument handling\n");
        ++failures;
    }
}

void test_scope() {
    // The MCR-16 slide yaw: Intel's FCOS is one unit from the nearest value.
    const Extended yaw{0x1.128f08c1eca5cp+1};
    const auto outside = dmath::from_extended(dmath::cos(yaw));
    {
        const dmath::PortableTrigonometry outer;
        const auto shared = dmath::from_extended(dmath::cos(yaw));
        expect_bits(shared.hi, -0x1.1618ce25a8101p-1, "shared slide cos hi", 0);
        expect_bits(shared.lo, -0x1.ff8p-55, "shared slide cos lo", 0);
        { const dmath::PortableTrigonometry inner; }
        expect_bits(dmath::from_extended(dmath::cos(yaw)).lo, shared.lo, "nested scope", 0);
        // Other threads, such as a race on this computer, are not affected.
        std::thread([&] {
            expect_bits(dmath::from_extended(dmath::cos(yaw)).lo, outside.lo, "other thread", 0);
        }).join();
    }
    expect_bits(dmath::from_extended(dmath::cos(yaw)).lo, outside.lo, "scope end", 0);
}

// The same digest on every supported build is the cross-platform claim;
// the LAN compatibility check carries it.
void test_digest() {
    constexpr std::uint64_t expected = 0xba6e300894d16d37ULL;
    const auto digest = dmath::self_test_digest();
    if (digest != expected) {
        std::fprintf(stderr, "self-test digest %016llx, expected %016llx\n",
                     static_cast<unsigned long long>(digest),
                     static_cast<unsigned long long>(expected));
        ++failures;
    }
    // The LAN admission value: one for Intel, AMD and ARM64.
    constexpr std::uint64_t admission = 0x038a607b89472361ULL;
    const auto fingerprint = dmath::arithmetic_fingerprint();
    if (fingerprint != admission) {
        std::fprintf(stderr, "arithmetic fingerprint %016llx, expected %016llx\n",
                     static_cast<unsigned long long>(fingerprint),
                     static_cast<unsigned long long>(admission));
        ++failures;
    }
}

} // namespace

int main() {
    test_vectors();
    test_special_values();
    test_scope();
    test_digest();
    std::printf("arithmetic fingerprint %016llx\n",
                static_cast<unsigned long long>(dmath::arithmetic_fingerprint()));
    if (failures)
        std::fprintf(stderr, "%d deterministic math checks failed\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
