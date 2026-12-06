//	train simulator file viewer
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

#include <vsg/all.h>
#include <vsgXchange/all.h>
#include <iostream>
#include "mstsace.h"
#include "mstsroute.h"
#include "mstsshape.h"
#include "camerac.h"
#include "gltf.h"

bool overcast= true;

vsg::ref_ptr<vsg::Node> createTextureQuad(vsg::ref_ptr<vsg::Data> sourceData,
  vsg::ref_ptr<vsg::Options> options)
{
	auto builder= vsg::Builder::create();
	builder->options= options;
	vsg::StateInfo state;
	state.image= sourceData;
	state.lighting= false;
	vsg::GeometryInfo geom;
	geom.dy.set(0.0f, 0.0f, 1.0f);
	geom.dz.set(0.0f, -1.0f, 0.0f);
	return builder->createQuad(geom, state);
}

struct PrintVisitor : public vsg::Inherit<vsg::Visitor, PrintVisitor>
{
	std::vector<vsg::dmat4> stack;
	int nmt= 0;
	bool verbose= false;
	int dsinc= 20;
	PrintVisitor() {
	}
	void ident() {
		for (int i=0; i<stack.size(); i++)
			std::cerr<<"  ";
	}
	void printExtras(vsg::Object& obj) {
		if (!verbose)
			return;
		if (auto extras= obj.getObject("extras")) {
			ident();
			std::cerr<<"  extras "<<extras<<"\n";
			if (extras->getAuxiliary()) {
				for (auto i: extras->getAuxiliary()->userObjects) {
					ident();
					std:cerr<<"   "<<i.first<<"\n";
				}
			}
			vsg::AsciiOutput out(std::cerr);
			out.writeObject("extras",extras);
		}
	}
	void apply(vsg::Object& o) override {
		printExtras(o);
		o.traverse(*this);
	}
	void apply(vsg::Light& light) override {
		ident();
		std::cerr<<"light "<<light.name<<"\n";
		printExtras(light);
		light.traverse(*this);
	}
	void apply(vsg::Animation& anim) override {
		ident();
		std::cerr<<"animation "<<anim.name<<"\n";
		printExtras(anim);
		anim.traverse(*this);
	}
	void apply(vsg::DepthSorted& ds) override {
//		ds.binNumber+= dsinc--;;
		ident();
		std::cerr<<"depthsorted "<<stack.size()<<" "<<ds.binNumber<<"  "<<
		  stack.back()*ds.bound.center<<"  "<<ds.bound.radius<<"\n";
		ds.traverse(*this);
	}
	void apply(vsg::ColorBlendState& cbs) override {
		std::cerr<<"colorblandstate\n";
	}
	void apply(vsg::MatrixTransform& mt) override {
		if (stack.empty()) {
			stack.push_back(mt.matrix);
		} else {
			stack.push_back(stack.back()*mt.matrix);
		}
		int n= ++nmt;
		std::string name;
		mt.getValue("name",name);
		ident();
		std::cerr<<"mt "<<name<<" depth "<<stack.size()<<" children "<<(nmt-n)<<"\n";
//		std::cerr<<"  matrix "<<stack.back()<<"\n";
		printExtras(mt);
		mt.traverse(*this);
		stack.pop_back();
	}
};

int main(int argc, char** argv)
{
	auto options= vsg::Options::create();
	auto windowTraits= vsg::WindowTraits::create();
	windowTraits->windowTitle= "tsviewer";
	vsg::CommandLine arguments(&argc, argv);
	windowTraits->debugLayer= arguments.read({"--debug","-d"});
	windowTraits->apiDumpLayer= arguments.read({"--api","-a"});
	if (arguments.read({"--fullscreen", "--fs"}))
	windowTraits->fullscreen= true;
	if (arguments.read({"--window", "-w"}, windowTraits->width,
	  windowTraits->height)) {
		windowTraits->fullscreen= false;
	}
	arguments.read("--screen", windowTraits->screenNum);
	arguments.read("--display", windowTraits->display);
	if (arguments.errors())
		return arguments.writeErrorMessages(std::cerr);
	options->add(vsgXchange::all::create());
	options->add(MstsAceReaderWriter::create());
	options->add(MstsShapeReaderWriter::create());
	options->add(MstsRouteReader::create());
	options->add(MstsTerrainReader::create());
	options->setObject("gltf::Builder",GltfBuilder::create());
//	vsg::Logger::instance()->level= vsg::Logger::LOGGER_DEBUG;;
	vsg::Logger::instance()->level= vsg::Logger::LOGGER_OFF;;
	bool printExtras= arguments.read({"--pe"});

	auto scene= vsg::Group::create();
	for (int i=1; i<argc; ++i) {
		vsg::Path filename= arguments[i];
		auto object= vsg::read(filename, options);
		if (auto node= object.cast<vsg::Node>()) {
			scene->addChild(node);
		} else if (auto data= object.cast<vsg::Data>()) {
			if (auto textureGeometry=
			  createTextureQuad(data, options)) {
				scene->addChild(textureGeometry);
			}
		}
		arguments.remove(i, 1);
		--i;
	}
	if (scene->children.empty()) {
		std::cout<<"No scene loaded."<<std::endl;
		return 1;
	}
	PrintVisitor printVisitor;
	printVisitor.verbose= printExtras;
//	scene->accept(printVisitor);
	auto aLight= vsg::AmbientLight::create();
	aLight->color.set(1,1,1);
	aLight->intensity= .4;
	scene->addChild(aLight);
	auto dLight1= vsg::DirectionalLight::create();
	dLight1->color.set(1,1,1);
	dLight1->intensity= .6;
	dLight1->direction.set(0,-1,-1);
	scene->addChild(dLight1);
//	auto dLight2= vsg::DirectionalLight::create();
//	dLight2->color.set(.8,.8,.8);
//	dLight2->intensity= 1;
//	dLight2->direction.set(-1,1,.5);
//	scene->addChild(dLight2);
//	vsg::write(scene,"test.vsgt");

	auto viewer= vsg::Viewer::create();
	vsg::ref_ptr<vsg::Window> window(vsg::Window::create(windowTraits));
	if (!window) {
		std::cout<<"Could not create window."<<std::endl;
		return 1;
	}
	auto instance = window->getOrCreateInstance();
	auto surface = window->getOrCreateSurface();
	auto physicalDevice = instance->getPhysicalDevice(windowTraits->queueFlags, surface,
	  {VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU, VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU});
	auto properties = physicalDevice->getProperties();
//	std::cout << "selected " << properties.deviceName << std::endl;
	window->setPhysicalDevice(physicalDevice);
	viewer->addWindow(window);

	vsg::ComputeBounds computeBounds;
	scene->accept(computeBounds);
	std::cout<<"bounding box "<<computeBounds.bounds<<"\n";
	vsg::dvec3 center=
	  (computeBounds.bounds.min+computeBounds.bounds.max)*0.5;
	auto size= computeBounds.bounds.max-computeBounds.bounds.min;
	double radius= vsg::length(size)*0.6;
	double nearFarRatio= 0.0001;
	auto lookAt= vsg::LookAt::create(center+vsg::dvec3(0.0,
	  -radius*3.5, 0.0), center, vsg::dvec3(0.0, 0.0, 1.0));
	if (mstsRoute)
		lookAt= vsg::LookAt::create(center+vsg::dvec3(0,0,radius*3.5),
		  center,vsg::dvec3(0,1,0));
	vsg::ref_ptr<vsg::ProjectionMatrix> perspective;
	perspective= vsg::Perspective::create(30.0,
	  static_cast<double>(window->extent2D().width) /
	  static_cast<double>(window->extent2D().height),
	  nearFarRatio*radius, radius * 4.5);
	auto camera= vsg::Camera::create(perspective, lookAt,
	  vsg::ViewportState::create(window->extent2D()));

	viewer->addEventHandler(vsg::CloseHandler::create(viewer));
	viewer->addEventHandler(vsg::WindowResizeHandler::create());
	if (mstsRoute)
		viewer->addEventHandler(CameraController::create(camera,scene));
	auto tb= vsg::Trackball::create(camera);
	tb->panButtonMask= vsg::BUTTON_MASK_3;
	tb->zoomButtonMask= vsg::BUTTON_MASK_2;
	tb->supportsThrow= false;
	viewer->addEventHandler(tb);

	auto commandGraph=
	  vsg::createCommandGraphForView(window, camera, scene);
	viewer->assignRecordAndSubmitTaskAndPresentation({commandGraph});
	viewer->compile();
	for (auto& task: viewer->recordAndSubmitTasks) {
		if (task->databasePager) {
			task->databasePager->
			  targetMaxNumPagedLODWithHighResSubgraphs= 25;
		}
	}

	while (viewer->advanceToNextFrame()) {
		viewer->handleEvents();
		viewer->update();
		viewer->recordAndSubmit();
		viewer->present();
	}
	return 0;
}
