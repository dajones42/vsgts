//	modified gltf builder
//	changes handling of blending
//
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
#include <cmath>
#include <numbers>
#include <list>
#include <vsg/all.h>

#include "gltf.h"

GltfBuilder::GltfBuilder()
{
}

vsg::ref_ptr<vsg::DescriptorConfigurator> GltfBuilder::createMaterial(
  vsg::ref_ptr<vsgXchange::gltf::Material> gltfMaterial)
{
	if (auto unlit= gltfMaterial->extension<vsgXchange::gltf::KHR_materials_unlit>("KHR_materials_unlit")) {
		return createUnlitMaterial(gltfMaterial);
	} else if (gltfMaterial->alphaMode != "BLEND") {
		return createPbrMaterial(gltfMaterial);
	} else {
		auto& tinfo= gltfMaterial->pbrMetallicRoughness.baseColorTexture;
		if (tinfo.index) {
			auto& texture= vsg_textures[tinfo.index.value];
			if (auto ubv4a= dynamic_cast<vsg::ubvec4Array2D*>(texture.image.get())) {
				int n255= 0;
				for (int i=0; i<ubv4a->width()*ubv4a->height(); i++) {
					auto& p= ubv4a->at(i);
					if (p[3] == 255)
						n255++;
					else
						break;
				}
				if (n255 == ubv4a->width()*ubv4a->height())
					gltfMaterial->alphaMode= "OPAQUE";
			}
		}
		std::cerr<<"create pbr "<<gltfMaterial->name<<" "<<gltfMaterial->alphaMode<<"\n";
		auto vsgMaterial= createPbrMaterial(gltfMaterial);
		if (gltfMaterial->alphaMode == "OPAQUE") {
			auto pbrMatValue= vsg::PbrMaterialValue::create();
			auto& pbrMat= pbrMatValue->value();
			if (gltfMaterial->pbrMetallicRoughness.baseColorFactor.values.size() == 4) {
				auto& v= gltfMaterial->pbrMetallicRoughness.baseColorFactor.values;
				pbrMat.baseColorFactor.set(v[0],v[1],v[2],v[3]);
			}
			pbrMat.metallicFactor= gltfMaterial->pbrMetallicRoughness.metallicFactor;
			pbrMat.roughnessFactor= gltfMaterial->pbrMetallicRoughness.roughnessFactor;
			if (gltfMaterial->emissiveFactor.values.size() >= 3) {
				auto& v= gltfMaterial->emissiveFactor.values;
				pbrMat.emissiveFactor.set(v[0],v[1],v[2],1);
			}
			vsgMaterial->defines.insert("VSG_ALPHA_TEST");
			pbrMat.alphaMaskCutoff= .05;
			vsgMaterial->assignDescriptor("material",pbrMatValue);
		}
		return vsgMaterial;
	}
}
