// Copyright (c) 2021 Sultim Tsyrendashiev
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#version 460

layout (location = 0) in vec3 position;
layout (location = 1) in vec4 color;
layout (location = 2) in vec2 texCoord;

layout (location = 0) out vec4 outColor;
layout (location = 1) out vec2 outTexCoord;
layout (location = 2) out vec3 outSkyWorldPosition;
layout (location = 3) flat out vec3 outLocalCamera;
layout (location = 4) flat out mat4 outEffectProjection;

layout(push_constant) uniform RasterizerVert_BT
{
    layout(offset = 0) mat4 viewProj;
} rasterizerVertInfo;

layout (constant_id = 0) const uint applyVertexColorGamma = 0;

void main()
{
    if (applyVertexColorGamma != 0)
    {
        outColor = vec4(pow(color.rgb, vec3(2.2)), color.a);
    }
    else
    {
        outColor = color;
    }

    outTexCoord = texCoord;
    outSkyWorldPosition = position;
    vec4 localCamera=inverse(rasterizerVertInfo.viewProj)*vec4(0,0,1,0);
    outLocalCamera=localCamera.xyz/(abs(localCamera.w)>.000001?localCamera.w:.000001);
    outEffectProjection=rasterizerVertInfo.viewProj;
    gl_Position = rasterizerVertInfo.viewProj * vec4(position, 1.0);
}
