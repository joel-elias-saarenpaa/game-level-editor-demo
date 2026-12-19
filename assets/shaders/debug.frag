#version 460

layout(location = 0) in vec4 fragColor;
layout(location = 0) out vec4 outColor;

void main() {
  outColor = vec4(0.2, 1.0, 0.3, 0.5);
  // outColor = fragColor
}
