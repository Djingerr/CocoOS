#version 440
// Une jaquette du carrousel en graphismes allégés (Theme.lite, CoverFlow) : l'image recadrée aux coins
// arrondis, le dégradé bas des latérales (leur titre) et l'assombrissement de Cover.frag, rien d'autre.
// 6 fois moins d'instructions sur un Raspberry Pi 3. Mêmes noms que Cover.frag : mêmes propriétés QML.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 coverSize;
    float radius;
    float dim;
    float shade;
    float reveal;
    vec2 crop;
};
layout(binding = 1) uniform sampler2D source;

void main() {
    vec2 q = abs(qt_TexCoord0 - 0.5) * coverSize - (coverSize * 0.5 - radius);
    float alpha = clamp(0.5 + radius - length(max(q, 0.0)), 0.0, 1.0);
    vec4 col = mix(vec4(0.07), texture(source, (qt_TexCoord0 - 0.5) * crop + 0.5), reveal);
    col.rgb *= (1.0 - dim) * (1.0 - shade * clamp((qt_TexCoord0.y - 0.52) / 0.48, 0.0, 1.0));
    fragColor = col * alpha * qt_Opacity;
}
