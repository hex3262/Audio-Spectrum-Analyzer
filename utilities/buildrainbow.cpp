#include <stdio.h>
#include <math.h>
#include <cstdint>

struct RGB { float r, g, b; };
struct LC  { float L, C; };

static RGB oklab_to_linear_srgb(float L, float a, float b) {
  float l_ = L + 0.3963377774f * a + 0.2158037573f * b;
  float m_ = L - 0.1055613458f * a - 0.0638541728f * b;
  float s_ = L - 0.0894841775f * a - 1.2914855480f * b;

  float l = l_ * l_ * l_;
  float m = m_ * m_ * m_;
  float s = s_ * s_ * s_;

  return {
    +4.0767416621f * l - 3.3077115913f * m + 0.2309699292f * s,
    -1.2684380046f * l + 2.6097574011f * m - 0.3413193965f * s,
    -0.0041960863f * l - 0.7034186147f * m + 1.7076147010f * s
  };
}

// Finds maximum saturation (S = C/L) in sRGB for unit hue vector (a_, b_)
static float compute_max_saturation(float a_, float b_) {
  float k0, k1, k2, k3, k4, wl, wm, ws;

  if (-1.88170328f * a_ - 0.80936493f * b_ > 1.0f) {
    // Red component limits gamut
    k0 = +1.19086277f; k1 = +1.76576728f; k2 = +0.59662641f;
    k3 = +0.75515197f; k4 = +0.56771245f;
    wl = +4.0767416621f; wm = -3.3077115913f; ws = +0.2309699292f;
  } else if (1.81444104f * a_ - 1.19445276f * b_ > 1.0f) {
    // Green component limits gamut
    k0 = +0.73956515f; k1 = -0.45954404f; k2 = +0.08285427f;
    k3 = +0.12541070f; k4 = +0.14503204f;
    wl = -1.2684380046f; wm = +2.6097574011f; ws = -0.3413193965f;
  } else {
    // Blue component limits gamut
    k0 = +1.35733652f; k1 = -0.00915799f; k2 = -1.15130210f;
    k3 = -0.50559606f; k4 = +0.00692167f;
    wl = -0.0041960863f; wm = -0.7034186147f; ws = +1.7076147010f;
  }

  float S = k0 + k1 * a_ + k2 * b_ + k3 * a_ * a_ + k4 * a_ * b_;

  // One Halley refinement step for exact boundary precision
  float k_l = +0.3963377774f * a_ + 0.2158037573f * b_;
  float k_m = -0.1055613458f * a_ - 0.0638541728f * b_;
  float k_s = -0.0894841775f * a_ - 1.2914855480f * b_;

  float l_ = 1.0f + S * k_l;
  float m_ = 1.0f + S * k_m;
  float s_ = 1.0f + S * k_s;

  float l = l_ * l_ * l_;
  float m = m_ * m_ * m_;
  float s = s_ * s_ * s_;

  float l_dS = 3.0f * k_l * l_ * l_;
  float m_dS = 3.0f * k_m * m_ * m_;
  float s_dS = 3.0f * k_s * s_ * s_;

  float l_dS2 = 6.0f * k_l * k_l * l_;
  float m_dS2 = 6.0f * k_m * k_m * m_;
  float s_dS2 = 6.0f * k_s * k_s * s_;

  float f  = wl * l     + wm * m     + ws * s;
  float f1 = wl * l_dS  + wm * m_dS  + ws * s_dS;
  float f2 = wl * l_dS2 + wm * m_dS2 + ws * s_dS2;

  S = S - f * f1 / (f1 * f1 - 0.5f * f * f2);
  return S;
}

// Finds cusp (L_cusp, C_cusp) of the sRGB gamut triangle for unit hue (a_, b_)
static LC find_cusp(float a_, float b_) {
  float S_cusp = compute_max_saturation(a_, b_);
  RGB rgb_at_max = oklab_to_linear_srgb(1.0f, S_cusp * a_, S_cusp * b_);
  float max_rgb = fmaxf(fmaxf(rgb_at_max.r, rgb_at_max.g), rgb_at_max.b);
  float L_cusp = cbrtf(1.0f / max_rgb);
  float C_cusp = L_cusp * S_cusp;
  return { L_cusp, C_cusp };
}

// Okhsv (h, s, v in [0, 1]) -> linear sRGB (r, g, b in [0, 1])
RGB okhsv_to_linear_srgb(float h, float s, float v) {
  float a_ = cosf(2.0f * M_PI * h);
  float b_ = sinf(2.0f * M_PI * h);

  LC cusp = find_cusp(a_, b_);
  float S_max = cusp.C / cusp.L;
  float T_max = cusp.C / (1.0f - cusp.L);
  float S_0 = 0.5f;
  float k = 1.0f - S_0 / S_max;

  float L_v = 1.0f     - s * S_0 / (S_0 + T_max - T_max * k * s);
  float C_v = s * T_max * S_0 / (S_0 + T_max - T_max * k * s);

  float L = v * L_v;
  float C = v * C_v;

  // Toe adjustment for perceptual uniformity near black
  float L_vt = oklab_to_linear_srgb(L_v, C_v * a_, C_v * b_).r; // scale proxy
  (void)L_vt; // unused when v = 1.0; full toe curve below:
  const float k1 = 0.206f;
  const float k2 = 0.03f;
  const float k3 = (1.0f + k1) / (1.0f + k2);

  float L_new = 0.5f * (k3 * L - k1 + sqrtf((k3 * L - k1) * (k3 * L - k1) + 4.0f * k2 * k3 * L));
  if (L > 0.0f) C *= L_new / L;
  L = L_new;

  // Rescale for non-unit v if v < 1.0
  if (v < 1.0f && v > 0.0f) {
    float L_v_new = 0.5f * (k3 * L_v - k1 + sqrtf((k3 * L_v - k1) * (k3 * L_v - k1) + 4.0f * k2 * k3 * L_v));
    float C_v_new = C_v * (L_v_new / L_v);
    RGB rgb_scale = oklab_to_linear_srgb(L_v_new, C_v_new * a_, C_v_new * b_);
    float scale_L = cbrtf(1.0f / fmaxf(fmaxf(rgb_scale.r, rgb_scale.g), rgb_scale.b));
    L *= scale_L;
    C *= scale_L;
  }

  return oklab_to_linear_srgb(L, C * a_, C * b_);
}

// Compute perceptual lightness L directly from linear RGB
static float linear_srgb_to_oklab_L(float r, float g, float b) {
  float l = 0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b;
  float m = 0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b;
  float s = 0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b;

  float l_ = cbrtf(l);
  float m_ = cbrtf(m);
  float s_ = cbrtf(s);

  return 0.2104542553f * l_ + 0.7936177850f * m_ - 0.0040720468f * s_;
}

const char* spaces(int value) {
  if (value < 10)  return "  ";
  if (value < 100) return " ";
  return "";
}

const float redHueOffset = 29.76f / 360.0f; // Aligns pixel 0 with red and pixel 27 with 264° blue

int main() {
  const float strength = 0.55f;

  printf("const struct colortuple rainbow[42] = {\n");
  for (uint8_t i = 0; i < 42; i++) {
    float h = fmodf(redHueOffset + (float)i / 42.0f, 1.0f);
    RGB c = okhsv_to_linear_srgb(h, 1.0f, 1.0f);
    float r = fminf(fmaxf(c.r, 0.0f), 1.0f);
    float g = fminf(fmaxf(c.g, 0.0f), 1.0f);
    float b = fminf(fmaxf(c.b, 0.0f), 1.0f);

    // 1. Measure perceptual lightness L (ranges from ~0.452 for blue to ~0.968 for yellow)
    float L = linear_srgb_to_oklab_L(r, g, b);

    // 2. Compress L toward blue's lightness (0.452f)
    //    strength = 0.0f -> original Okhsv brightness
    //    strength = 1.0f -> exact equal perceptual brightness across all colors
    //    strength = 0.75f -> great sweet spot: bright blue + vivid, smooth yellow/orange
    const float strength = 0.75f;
    const float blueL = 0.452f;
    // Smoothly compresses [0.452, 0.968] without a hard knee at blueL
    float normL = (L - 0.452f) / (0.968f - 0.452f); // 0.0 at blue, 1.0 at yellow
    normL = fminf(fmaxf(normL, 0.0f), 1.0f);
    float targetL = 0.452f + (1.0f - strength) * (0.968f - 0.452f) * normL;

    // 3. Convert perceptual lightness ratio (targetL / L) to linear LED power ratio (cube it)
    float powerScale = (L > 0.0f) ? powf(targetL / L, 3.0f) : 1.0f;

    uint8_t r8 = (uint8_t)roundf(r * powerScale * 255.0f);
    uint8_t g8 = (uint8_t)roundf(g * powerScale * 255.0f);
    uint8_t b8 = (uint8_t)roundf(b * powerScale * 255.0f);

    printf(" { %s%u, %s%u, %s%u }, ", spaces(r8), r8, spaces(g8), g8, spaces(b8), b8);
    if (((i + 1) % 7) == 0)
      printf("\n");
  }
  printf("};\n");
  return 0;
}
