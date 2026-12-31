#version 450
layout(input_attachment_index=0, binding=0, set=0) uniform subpassInput previous;
layout(location=0) out vec4 result;
void main() {
    result = subpassLoad(previous).bgra;
}
