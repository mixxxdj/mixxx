#version 440
precision highp float;
precision highp int;
#define MIXXX_TEXTURE texture
#define MIXXX_FRAG_COLOR fragColor
#define MIXXX_FIRST_LINE 1
layout(std140, binding = 0) uniform buf {
    highp mat4 matrix;
    highp vec4 frame;
    highp vec4 frameOffset;
    highp vec4 layout_;
    highp vec4 gain;
    highp vec4 lowColor;
    highp vec4 midColor;
    highp vec4 highColor;
    highp vec4 axesColor;
    highp vec4 view;
    highp vec4 params0;
    highp vec4 params1;
    highp vec4 params2;
    highp vec4 params3;
    highp vec4 options;
    highp vec4 signalColor;
    highp vec4 stemGain;
    highp vec4 stemOrder;
    highp vec4 stemStyle;
    highp vec4 stemColor0;
    highp vec4 stemColor1;
    highp vec4 stemColor2;
    highp vec4 stemColor3;
    highp vec4 lowFilteredColor;
    highp vec4 midFilteredColor;
    highp vec4 highFilteredColor;
    highp vec4 stack;
    highp vec4 stackArea;
    highp vec4 trackLevel;
    highp vec4 trackPeak;
    highp vec4 deckState;
    highp vec4 positions;
    highp vec4 beatGrid;
    highp vec4 trackColor;
    highp vec4 marks[24];
}
ubuf;
layout(binding = 1) uniform sampler2D texture1;
layout(location = 0) in highp vec2 vPosition;
layout(location = 0) out highp vec4 fragColor;
