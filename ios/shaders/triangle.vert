#version 450
layout(location = 0) out vec4 color;
const vec2 positions[3] = vec2[](vec2(0.0, -0.72), vec2(0.72, 0.65), vec2(-0.72, 0.65));
const vec3 colors[3] = vec3[](vec3(0.25, 0.91, 0.72), vec3(0.32, 0.46, 1.0), vec3(0.26, 0.77, 0.93));
void main() {
    gl_Position = vec4(positions[gl_VertexIndex], 0.0, 1.0);
    color = vec4(colors[gl_VertexIndex], 1.0);
}
