/*
Copyright © 2026 Doug Jones

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
*/
#include <iostream>
#include <vsg/all.h>

#include "shaders.h"

static const char* smokeVert= R"(
#version 450
#extension GL_ARB_separate_shader_objects : enable

layout(push_constant) uniform PushConstants {
	mat4 projection;
	mat4 modelView;
} pc;

layout(location = 0) in vec3 vsg_Vertex;
layout(location = 1) in vec3 vsg_Normal;
layout(location = 2) in vec2 vsg_TexCoord0;
layout(location = 6) in vec4 vsg_Color;
layout(location = 7) in vec4 vsg_Translation_scaleDistance;

layout(location = 0) out vec3 eyePos;
layout(location = 1) out vec3 normalDir;
layout(location = 2) out vec4 vertexColor;
layout(location = 3) out vec3 viewDir;
layout(location = 4) out vec2 texCoord[1];

out gl_PerVertex{
	vec4 gl_Position;
};

mat4 computeBillboadMatrix(vec4 center_eye, float scale)
{
	mat4 S= mat4(scale, 0.0, 0.0, 0.0,
	              0.0, scale, 0.0, 0.0,
	              0.0, 0.0, scale, 0.0,
	              0.0, 0.0, 0.0, 1.0);
	mat4 T= mat4(1.0, 0.0, 0.0, 0.0,
	              0.0, 1.0, 0.0, 0.0,
	              0.0, 0.0, 1.0, 0.0,
	              center_eye.x, center_eye.y, center_eye.z, 1.0);
	return T*S;
}

void main()
{
	vec4 vertex= vec4(vsg_Vertex, 1.0);
	vec4 normal= vec4(vsg_Normal, 0.0);
	float alpha= vsg_Translation_scaleDistance.w;
	float scale= 1 + vsg_Translation_scaleDistance.z + 4*(1-alpha);
	mat4 mv= computeBillboadMatrix(pc.modelView * vec4(vsg_Translation_scaleDistance.xyz, 1.0), scale);
	gl_Position= (pc.projection * mv) * vertex;
	eyePos= (mv * vertex).xyz;
	viewDir= -(mv * vertex).xyz;
	normalDir= (mv * normal).xyz;
	vertexColor= vec4(vsg_Color.rgb, alpha*alpha);
	texCoord[0]= vsg_TexCoord0;
}
)";

static const char* smokeFrag= R"(
#version 450
#extension GL_ARB_separate_shader_objects : enable

#define VIEW_DESCRIPTOR_SET 0
#define MATERIAL_DESCRIPTOR_SET 1

layout(set = MATERIAL_DESCRIPTOR_SET, binding = 0) uniform sampler2D diffuseMap;
layout(set = MATERIAL_DESCRIPTOR_SET, binding = 10) uniform MaterialData
{
	vec4 ambientColor;
	vec4 diffuseColor;
	vec4 specularColor;
	vec4 emissiveColor;
	float shininess;
	float alphaMask;
	float alphaMaskCutoff;
} material;

layout(constant_id = 3) const int lightDataSize = 256;
layout(set = VIEW_DESCRIPTOR_SET, binding = 0) uniform LightData
{
	vec4 values[lightDataSize];
} lightData;

layout(location = 0) in vec3 eyePos;
layout(location = 1) in vec3 normalDir;
layout(location = 2) in vec4 vertexColor;
layout(location = 3) in vec3 viewDir;
layout(location = 4) in vec2 texCoord[1];

layout(location = 0) out vec4 outColor;

void main()
{
	vec4 diffuseColor= vertexColor * texture(diffuseMap,texCoord[0].st);
	if (diffuseColor.a < material.alphaMaskCutoff)
		discard;
	vec3 nd= normalize(normalDir);
	vec3 vd= normalize(viewDir);
	vec3 color = vec3(0.0, 0.0, 0.0);
	vec4 lightNums= lightData.values[0];
	int numAmbientLights= int(lightNums[0]);
	int numDirectionalLights= int(lightNums[1]);
	int lightDataIndex= 1;
	for (int i=0; i<numAmbientLights; ++i) {
		vec4 lightColor= lightData.values[lightDataIndex++];
		color+= (diffuseColor.rgb * lightColor.rgb) * lightColor.a;
	}
	for (int i=0; i<numDirectionalLights; ++i) {
		vec4 lightColor= lightData.values[lightDataIndex++];
		vec3 direction= -lightData.values[lightDataIndex++].xyz;
		int shadowMapCount = int(lightData.values[lightDataIndex].r);
		if (shadowMapCount > 0)
			lightDataIndex+= 1 + 8 * shadowMapCount;
		else
			lightDataIndex++;
		vec3 hd= normalize(direction+vd);
		float intensity= lightColor.a * max(dot(direction,hd), 0.0);
		color+= (diffuseColor.rgb * lightColor.rgb) * intensity;
	}
	outColor.rgb= color;
	outColor.a= diffuseColor.a;
}
)";

static const char* vegVert= R"(
#version 450
#extension GL_ARB_separate_shader_objects : enable

layout(push_constant) uniform PushConstants {
	mat4 projection;
	mat4 modelView;
} pc;

layout(location = 0) in vec3 vsg_Vertex;
layout(location = 1) in vec3 vsg_Normal;
layout(location = 2) in vec2 vsg_TexCoord0;
layout(location = 6) in vec4 vsg_Color;
layout(location = 7) in vec4 vsg_Translation_scaleDistance;

layout(location = 0) out vec3 eyePos;
layout(location = 1) out vec3 normalDir;
layout(location = 2) out vec4 vertexColor;
layout(location = 3) out vec3 viewDir;
layout(location = 4) out vec2 texCoord[1];

out gl_PerVertex{
	vec4 gl_Position;
};

void main()
{
	vec4 vertex= vec4(vsg_Vertex, 1.0);
	vec4 normal= vec4(vsg_Normal, 0.0);
	gl_Position= (pc.projection * pc.modelView) * vertex;
	eyePos= (pc.modelView * vertex).xyz;
	viewDir= -(pc.modelView * vertex).xyz;
	normalDir= (pc.modelView * normal).xyz;
	vertexColor= vsg_Color;
	texCoord[0]= vsg_TexCoord0;
}
)";

static const char* vegFrag= R"(
#version 450
#extension GL_ARB_separate_shader_objects : enable

#define VIEW_DESCRIPTOR_SET 0
#define MATERIAL_DESCRIPTOR_SET 1

layout(set = MATERIAL_DESCRIPTOR_SET, binding = 0) uniform sampler2D diffuseMap;
layout(set = MATERIAL_DESCRIPTOR_SET, binding = 10) uniform MaterialData
{
	vec4 ambientColor;
	vec4 diffuseColor;
	vec4 specularColor;
	vec4 emissiveColor;
	float shininess;
	float alphaMask;
	float alphaMaskCutoff;
} material;

layout(constant_id = 3) const int lightDataSize = 256;
layout(set = VIEW_DESCRIPTOR_SET, binding = 0) uniform LightData
{
	vec4 values[lightDataSize];
} lightData;

layout(location = 0) in vec3 eyePos;
layout(location = 1) in vec3 normalDir;
layout(location = 2) in vec4 vertexColor;
layout(location = 3) in vec3 viewDir;
layout(location = 4) in vec2 texCoord[1];

layout(location = 0) out vec4 outColor;

void main()
{
	vec4 diffuseColor= vertexColor * texture(diffuseMap,texCoord[0].st);
	if (diffuseColor.a < material.alphaMaskCutoff)
		discard;
	vec3 nd= vec3(0,0,1);
	vec3 vd= normalize(viewDir);
	vec3 color = vec3(0.0, 0.0, 0.0);
	vec4 lightNums= lightData.values[0];
	int numAmbientLights= int(lightNums[0]);
	int numDirectionalLights= int(lightNums[1]);
	int lightDataIndex= 1;
	for (int i=0; i<numAmbientLights; ++i) {
		vec4 lightColor= lightData.values[lightDataIndex++];
		color+= (diffuseColor.rgb * lightColor.rgb) * lightColor.a;
	}
	for (int i=0; i<numDirectionalLights; ++i) {
		vec4 lightColor= lightData.values[lightDataIndex++];
		vec3 direction= -lightData.values[lightDataIndex++].xyz;
		int shadowMapCount = int(lightData.values[lightDataIndex].r);
		if (shadowMapCount > 0)
			lightDataIndex+= 1 + 8 * shadowMapCount;
		else
			lightDataIndex++;
		vec3 hd= normalize(direction+vd);
		float intensity= lightColor.a * max(dot(direction,hd), 0.0);
		color+= (diffuseColor.rgb * lightColor.rgb) * intensity;
	}
	outColor.rgb= color;
	outColor.a= diffuseColor.a;
}
)";

#define VIEW_DESCRIPTOR_SET 0
#define MATERIAL_DESCRIPTOR_SET 1

vsg::ref_ptr<vsg::ShaderSet> createShaderSet(const char* vert, const char* frag)
{
	auto vertexShader= vsg::ShaderStage::create(VK_SHADER_STAGE_VERTEX_BIT, "main", vert);
	auto fragmentShader= vsg::ShaderStage::create(VK_SHADER_STAGE_FRAGMENT_BIT, "main", frag);
	if (!vertexShader || !fragmentShader) {
		std::cerr<<"cannot create shaders "<<vertexShader.get()<<" "<<fragmentShader.get()<<"\n";
		return {};
	}
	auto shaderSet= vsg::ShaderSet::create(vsg::ShaderStages{vertexShader, fragmentShader});
	shaderSet->addAttributeBinding("vsg_Vertex", "", 0,
	  VK_FORMAT_R32G32B32_SFLOAT, vsg::vec3Array::create(1));
	shaderSet->addAttributeBinding("vsg_Normal", "", 1,
	  VK_FORMAT_R32G32B32_SFLOAT, vsg::vec3Array::create(1));
	shaderSet->addAttributeBinding("vsg_TexCoord0", "VSG_TEXTURECOORD_0", 2,
	  VK_FORMAT_R32G32_SFLOAT, vsg::vec2Array::create(1));
	shaderSet->addAttributeBinding("vsg_TexCoord1", "VSG_TEXTURECOORD_1", 3,
	  VK_FORMAT_R32G32_SFLOAT, vsg::vec2Array::create(1));
	shaderSet->addAttributeBinding("vsg_TexCoord2", "VSG_TEXTURECOORD_2", 4,
	  VK_FORMAT_R32G32_SFLOAT, vsg::vec2Array::create(1));
	shaderSet->addAttributeBinding("vsg_TexCoord3", "VSG_TEXTURECOORD_3", 5,
	  VK_FORMAT_R32G32_SFLOAT, vsg::vec2Array::create(1));
	shaderSet->addAttributeBinding("vsg_Color", "", 6,
	  VK_FORMAT_R32G32B32A32_SFLOAT, vsg::vec4Array::create(1), vsg::CoordinateSpace::LINEAR);
	shaderSet->addAttributeBinding("vsg_Translation_scaleDistance", "VSG_BILLBOARD", 7,
	  VK_FORMAT_R32G32B32A32_SFLOAT, vsg::vec4Array::create(1));
	shaderSet->addAttributeBinding("vsg_Translation", "VSG_INSTANCE_TRANSLATION", 7,
	  VK_FORMAT_R32G32B32_SFLOAT, vsg::vec3Array::create(1));
	shaderSet->addAttributeBinding("vsg_Rotation", "VSG_INSTANCE_ROTATION", 8,
	  VK_FORMAT_R32G32B32A32_SFLOAT, vsg::quatArray::create(1));
	shaderSet->addAttributeBinding("vsg_Scale", "VSG_INSTANCE_SCALE", 9,
	  VK_FORMAT_R32G32B32_SFLOAT, vsg::vec3Array::create(1));
	shaderSet->addAttributeBinding("vsg_JointIndices", "VSG_SKINNING", 10,
	  VK_FORMAT_R32G32B32A32_SINT, vsg::ivec4Array::create(1));
	shaderSet->addAttributeBinding("vsg_JointWeights", "VSG_SKINNING", 11,
	  VK_FORMAT_R32G32B32A32_SFLOAT, vsg::vec4Array::create(1));
	shaderSet->addDescriptorBinding("diffuseMap", "VSG_DIFFUSE_MAP", MATERIAL_DESCRIPTOR_SET, 0,
	  VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT,
	  vsg::ubvec4Array2D::create(1, 1, vsg::Data::Properties{VK_FORMAT_R8G8B8A8_UNORM}));
	shaderSet->addDescriptorBinding("detailMap", "VSG_DETAIL_MAP", MATERIAL_DESCRIPTOR_SET, 1,
	  VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT,
	  vsg::ubvec4Array2D::create(1, 1, vsg::Data::Properties{VK_FORMAT_R8G8B8A8_UNORM}));
	shaderSet->addDescriptorBinding("normalMap", "VSG_NORMAL_MAP", MATERIAL_DESCRIPTOR_SET, 2,
	  VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT,
	  vsg::vec3Array2D::create(1, 1, vsg::Data::Properties{VK_FORMAT_R32G32B32_SFLOAT}),
	  vsg::CoordinateSpace::LINEAR);
	shaderSet->addDescriptorBinding("aoMap", "VSG_LIGHTMAP_MAP", MATERIAL_DESCRIPTOR_SET, 3,
	  VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT,
	  vsg::vec4Array2D::create(1, 1, vsg::Data::Properties{VK_FORMAT_R32_SFLOAT}));
	shaderSet->addDescriptorBinding("emissiveMap", "VSG_EMISSIVE_MAP", MATERIAL_DESCRIPTOR_SET, 4,
	  VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT,
	  vsg::vec4Array2D::create(1, 1, vsg::Data::Properties{VK_FORMAT_R8G8B8A8_UNORM}));
	shaderSet->addDescriptorBinding("displacementMap", "VSG_DISPLACEMENT_MAP", MATERIAL_DESCRIPTOR_SET, 7,
	  VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_VERTEX_BIT,
	  vsg::floatArray2D::create(1, 1, vsg::Data::Properties{VK_FORMAT_R32_SFLOAT}), vsg::CoordinateSpace::LINEAR);
	shaderSet->addDescriptorBinding("displacementMapScale", "VSG_DISPLACEMENT_MAP", MATERIAL_DESCRIPTOR_SET, 8,
	  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT,
	  vsg::vec3Value::create(1.0f, 1.0f, 1.0f));
	shaderSet->addDescriptorBinding("material", "", MATERIAL_DESCRIPTOR_SET, 10,
	  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT,
	  vsg::PhongMaterialValue::create(), vsg::CoordinateSpace::LINEAR);
	shaderSet->addDescriptorBinding("texCoordIndices", "", MATERIAL_DESCRIPTOR_SET, 11,
	  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT,
	  vsg::TexCoordIndicesValue::create(), vsg::CoordinateSpace::LINEAR);
	shaderSet->addDescriptorBinding("jointMatrices", "VSG_SKINNING", MATERIAL_DESCRIPTOR_SET, 12,
	  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, vsg::mat4Value::create());
	shaderSet->addDescriptorBinding("lightData", "", VIEW_DESCRIPTOR_SET, 0,
	  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
	  vsg::vec4Array::create(64));
	shaderSet->addDescriptorBinding("viewportData", "", VIEW_DESCRIPTOR_SET, 1,
	  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
	  vsg::vec4Value::create(0, 0, 1280, 1024));
	shaderSet->addDescriptorBinding("shadowMaps", "", VIEW_DESCRIPTOR_SET, 2,
	  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT,
	  vsg::floatArray3D::create(1, 1, 1, vsg::Data::Properties{VK_FORMAT_R32_SFLOAT}));
	shaderSet->addDescriptorBinding("shadowMapDirectSampler", "VSG_SHADOWS_PCSS", VIEW_DESCRIPTOR_SET, 3,
	  VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr);
	shaderSet->addDescriptorBinding("shadowMapShadowSampler", "", VIEW_DESCRIPTOR_SET, 4,
	  VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr);
	shaderSet->addPushConstantRange("pc", "", VK_SHADER_STAGE_ALL, 0, 128);
	shaderSet->optionalDefines = {"VSG_GREYSCALE_DIFFUSE_MAP", "VSG_TWO_SIDED_LIGHTING", "VSG_POINT_SPRITE",
	  "VSG_SHADOWS_PCSS", "VSG_SHADOWS_SOFT", "VSG_SHADOWS_HARD", "SHADOWMAP_DEBUG", "VSG_ALPHA_TEST"};
	shaderSet->definesArrayStates.push_back(vsg::DefinesArrayState{{"VSG_INSTANCE_TRANSLATION"},
	  vsg::TranslationArrayState::create()});
	shaderSet->definesArrayStates.push_back(vsg::DefinesArrayState{{"VSG_INSTANCE_TRANSLATION",
	  "VSG_INSTANCE_ROTATION", "VSG_INSTANCE_SCALE"}, vsg::TranslationRotationScaleArrayState::create()});
	shaderSet->definesArrayStates.push_back(vsg::DefinesArrayState{{"VSG_INSTANCE_TRANSLATION",
	  "VSG_DISPLACEMENT_MAP"}, vsg::TranslationAndDisplacementMapArrayState::create()});
	shaderSet->definesArrayStates.push_back(vsg::DefinesArrayState{{"VSG_DISPLACEMENT_MAP"},
	  vsg::DisplacementMapArrayState::create()});
	shaderSet->definesArrayStates.push_back(vsg::DefinesArrayState{{"VSG_BILLBOARD"},
	  vsg::BillboardArrayState::create()});
	shaderSet->customDescriptorSetBindings.push_back(vsg::ViewDependentStateBinding::create(VIEW_DESCRIPTOR_SET));
	auto rs= vsg::RasterizationState::create();
	rs->depthClampEnable= VK_TRUE;
	shaderSet->defaultGraphicsPipelineStates.push_back(rs);
	return shaderSet;
}

vsg::ref_ptr<vsg::ShaderSet> getSmokeShaderSet(vsg::ref_ptr<vsg::Options> options)
{
	if (options) {
		auto i= options->shaderSets.find("smoke");
		if (i != options->shaderSets.end())
			return i->second;
	}
	auto shaderSet= createShaderSet(smokeVert,smokeFrag);
	if (shaderSet && options)
		options->shaderSets["smoke"]= shaderSet;
	return shaderSet;
}

vsg::ref_ptr<vsg::ShaderSet> getVegShaderSet(vsg::ref_ptr<vsg::Options> options)
{
	if (options) {
		auto i= options->shaderSets.find("veg");
		if (i != options->shaderSets.end())
			return i->second;
	}
	auto shaderSet= createShaderSet(vegVert,vegFrag);
	if (shaderSet && options)
		options->shaderSets["veg"]= shaderSet;
	return shaderSet;
}
