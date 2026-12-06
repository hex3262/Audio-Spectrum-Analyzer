#include <stdio.h>
#include <math.h>

struct colortuple {
  unsigned char r;
  unsigned char g;
  unsigned char b;
};

static inline float constrain(float amt, float low, float high) {
  return (amt < low) ? low : ((amt > high) ? high : amt);
}

char nospace[1] = {""};
char onespace[2] = {" "};
char twospaces[3] = {"  "};
char *spaces(int value) {
  if (value < 10)
    return(twospaces);
  if (value < 100)
    return(onespace);
  return(nospace);
}
struct colortuple rainbow[42];
int main() {
  // Chroma (saturation)
  const float C = 0.135; 
  // Base lightness
  const float baseL = 0.72; 

  printf("struct colortuple rainbow[42] = {\n");
  for (unsigned char i = 0; i < 42; i++) {
    float hueDeg = (360.0 * i) / 42.0;
    float hueRad = hueDeg * (M_PI / 180.0);

    // Oklab coordinates
    float L = baseL;
    float a = C * cos(hueRad);
    float b = C * sin(hueRad);

    // Oklab to linear LMS cone response
    float l_ = L + 0.3963377774 * a + 0.2158037573 * b;
    float m_ = L - 0.1055613458 * a - 0.0638541728 * b;
    float s_ = L - 0.0894841775 * a - 1.2914855480 * b;

    float l = l_ * l_ * l_;
    float m = m_ * m_ * m_;
    float s = s_ * s_ * s_;

    // Linear LMS to Linear sRGB
    float r_lin = +4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s;
    float g_lin = -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s;
    float b_lin = -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s;

    r_lin = constrain(r_lin, 0.0, 1.0);
    g_lin = constrain(g_lin, 0.0, 1.0);
    b_lin = constrain(b_lin, 0.0, 1.0);

    // Green/red attenuation
    float luma = 0.2126 * r_lin + 0.7152 * g_lin + 0.0722 * b_lin;
    float scale = 1.0 - (0.55 * (luma - 0.0722));
    if (scale > 1.0) scale = 1.0;

    rainbow[i].r = (unsigned char)(r_lin * scale * 255.0 + 0.5);
    rainbow[i].g = (unsigned char)(g_lin * scale * 255.0 + 0.5);
    rainbow[i].b = (unsigned char)(b_lin * scale * 255.0 + 0.5);
    printf(" { %s%u, %s%u, %s%u }, ", spaces(rainbow[i].r), rainbow[i].r, spaces(rainbow[i].g), rainbow[i].g, spaces(rainbow[i].b), rainbow[i].b);
    if (((i + 1) % 7) == 0)
      printf("\n");
  }
  printf("};\n");
}
