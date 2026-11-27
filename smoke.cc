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

#include "mstsroute.h"
#include "mstsace.h"
#include "smoke.h"
#include "ttosim.h"
#include "shaders.h"

SmokeModel::SmokeModel(int nParticles, float size, float exDist)
{
	particleSize= size;
	exhaustDistance= exDist;
	std::string path= mstsRoute->gTexturesDir+mstsRoute->dirSep+"smoke.ace";
	auto img= readCacheACEFile(path.c_str());
	float maxuv= 1;
	if (!img) {
		path= mstsRoute->gTexturesDir+mstsRoute->dirSep+"smokemain.ace";
		img= readCacheACEFile(path.c_str());
		maxuv= .25;
	}
	auto shaderSet= getSmokeShaderSet(mstsRoute->vsgOptions);;
	if (!shaderSet)
		shaderSet= vsg::createPhongShaderSet(mstsRoute->vsgOptions);
	auto matValue= vsg::PhongMaterialValue::create();
	matValue->value().alphaMask= 0;
	matValue->value().ambient= vsg::vec4(1,1,1,1);
	matValue->value().diffuse= vsg::vec4(1,1,1,1);
	matValue->value().specular= vsg::vec4(0,0,0,1);
	matValue->value().shininess= 0;
	vsg::ref_ptr<vsg::vec3Array> verts(new vsg::vec3Array(4));
	vsg::ref_ptr<vsg::vec2Array> texCoords(new vsg::vec2Array(4));
	vsg::ref_ptr<vsg::vec3Array> normals(new vsg::vec3Array(4));
	vsg::ref_ptr<vsg::vec4Array> colors(new vsg::vec4Array(4));
	auto indices= vsg::ushortArray::create({0,1,2,0,2,3});
	float sz= .5*particleSize;
	verts->at(0)= vsg::vec3(-sz,-sz,0);
	verts->at(1)= vsg::vec3(sz,-sz,0);
	verts->at(2)= vsg::vec3(sz,sz,0);
	verts->at(3)= vsg::vec3(-sz,sz,0);
	texCoords->at(0)= vsg::vec2(0,maxuv);
	texCoords->at(1)= vsg::vec2(maxuv,maxuv);
	texCoords->at(2)= vsg::vec2(maxuv,0);
	texCoords->at(3)= vsg::vec2(0,0);
	for (int i=0; i<4; i++) {
		normals->at(i)= vsg::vec3(0,0,1);
		colors->at(i)= vsg::vec4(1,1,1,1);
//		colors->at(i)= vsg::vec4(0,0,0,1);
	}
	positions= new vsg::vec4Array(nParticles);
	speeds= new vsg::vec4Array(nParticles);
	for (int i=0; i<nParticles; i++) {
		positions->at(i)= vsg::vec4(0,0,-1,0);
		speeds->at(i)= vsg::vec4(0,0,1,.33);
	}
	auto attributeArrays= vsg::DataList{verts,normals,texCoords,colors,positions};
	auto vid= vsg::VertexIndexDraw::create();
	vid->assignArrays(attributeArrays);
	vid->assignIndices(indices);
	vid->indexCount= 6;
	vid->instanceCount= nParticles;
	vid->firstIndex= 0;
	vid->vertexOffset= 0;
	vid->firstInstance= 0;
	auto gpConfig= vsg::GraphicsPipelineConfigurator::create(shaderSet);
	gpConfig->shaderHints->defines.insert("VSG_BILLBOARD");
	if (img) {
		auto sampler= vsg::Sampler::create();
		sampler->addressModeU= VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		sampler->addressModeV= VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		sampler->anisotropyEnable= VK_TRUE;
		sampler->maxAnisotropy= 16;
		mstsRoute->vsgOptions->sharedObjects->share(sampler);
		gpConfig->assignTexture("diffuseMap",img,sampler);
	}
	matValue->value().alphaMask= 1;
	matValue->value().alphaMaskCutoff= .2;
	gpConfig->shaderHints->defines.insert("VSG_ALPHA_TEST");
	gpConfig->assignDescriptor("material",matValue);
	gpConfig->enableArray("vsg_Vertex",VK_VERTEX_INPUT_RATE_VERTEX,12);
	gpConfig->enableArray("vsg_Normal",VK_VERTEX_INPUT_RATE_VERTEX,12);
	gpConfig->enableArray("vsg_TexCoord0",VK_VERTEX_INPUT_RATE_VERTEX,8);
	gpConfig->enableArray("vsg_Color",VK_VERTEX_INPUT_RATE_VERTEX,16);
	gpConfig->enableArray("vsg_Translation_scaleDistance",VK_VERTEX_INPUT_RATE_INSTANCE,16);
	auto colorBlendState= vsg::ColorBlendState::create();
	colorBlendState->configureAttachments(true);
//	for (auto& a: colorBlendState->attachments) {
//		a.dstColorBlendFactor= VK_BLEND_FACTOR_ONE;
//		a.colorBlendOp= VK_BLEND_OP_MAX;
//		a.alphaBlendOp= VK_BLEND_OP_MAX;
//		a.colorBlendOp= VK_BLEND_OP_MIN;
//		a.alphaBlendOp= VK_BLEND_OP_MIN;
//	}
	gpConfig->pipelineStates.push_back(colorBlendState);
	if (mstsRoute->vsgOptions->sharedObjects)
		mstsRoute->vsgOptions->sharedObjects->share(gpConfig,
		  [](auto gpc) { gpc->init(); });
	else
		gpConfig->init();
	vsg::StateCommands commands;
	gpConfig->copyTo(commands,mstsRoute->vsgOptions->sharedObjects);
	auto stateGroup= vsg::StateGroup::create();
	stateGroup->addChild(vid);
	stateGroup->stateCommands.swap(commands);
	stateGroup->prototypeArrayState= gpConfig->getSuitableArrayState();
	binNumber= 20;
	bound.set(0,0,0,1);
	child= stateGroup;
	positions->properties.dataVariance= vsg::DYNAMIC_DATA;
}

void SmokeModel::update(float dt, float dx, float dy, float smokeSpeed)
{
	if (dt==0)
		return;
	if (dx) {
		for (int i=0; i<positions->size(); i++)
			if (positions->at(i).w > 0)
				positions->at(i).x-= dx;
	}
	float dw= dt/3;
	auto sz= .1*particleSize;
	for (int i=0; i<positions->size(); i++) {
		float x= positions->at(i).w;
		float dz= dt*x*x*x*speeds->at(i).w;
		positions->at(i).z+= dz;
		positions->at(i).w-= dw;
		positions->at(i).x+= dt*speeds->at(i).x;
		positions->at(i).y+= dt*speeds->at(i).y;
		if (positions->at(i).w < 0) {
			positions->at(i)= vsg::vec4(0,0,-1,0);
		}
	}
	if (smokeSpeed > avgSmokeSpeed)
		avgSmokeSpeed= smokeSpeed;
	else
		avgSmokeSpeed= (1-dt)*avgSmokeSpeed + dt*smokeSpeed;
	if (smokeSpeed < .5)
		distance= -1;
	else if (distance < 0)
		distance= exhaustDistance;
	else
		distance+= fabs(dx);
	if (exhaustDistance && distance>=exhaustDistance) {
		distance= 0;
		auto n= positions->size();
		for (int i=0; i<n-1; i++) {
			positions->at(i)= positions->at(i+1);
			speeds->at(i)= speeds->at(i+1);
		}
		positions->at(n-1)= vsg::vec4(0,0,0,1);
		speeds->at(n-1).x= .2*(.5-drand48());
		speeds->at(n-1).y= .2*(.5-drand48());
		speeds->at(n-1).w= 1+8*smokeSpeed;
	}
	positions->dirty();
}
