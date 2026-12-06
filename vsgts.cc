//	main for vsg train simulator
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
#include <vsgImGui/RenderImGui.h>
#include <vsgImGui/SendEventsToImGui.h>
#include <iostream>
#include <chrono>

#include "parser.h"
#include "mstsace.h"
#include "mstsshape.h"
#include "mstsroute.h"
#include "mstsfile.h"
#include "camerac.h"
#include "trainc.h"
#include "tsgui.h"
#include "train.h"
#include "listener.h"
#include "ttosim.h"
#include "timetable.h"
#include "activity.h"
#include "signal.h"
#include "interlocking.h"
#include "gltf.h"

vsg::AmbientLight* ambLight;
vsg::DirectionalLight* dirLight;
bool overcast= true;
float maxALight= .1;
float maxDLight= .9;

void setOvercast(bool o)
{
	if (overcast= o) {
		maxALight= .5;
		maxDLight= .5;
	} else {
		maxALight= .1;
		maxDLight= .9;
	}
}

void initSim(vsg::ref_ptr<vsg::Group>& root)
{
	auto aLight= vsg::AmbientLight::create();
	aLight->color.set(1,1,1);
	aLight->intensity= .4;
	root->addChild(aLight);
	ambLight= aLight.get();
	auto dLight= vsg::DirectionalLight::create();
	dLight->color.set(1,1,1);
	dLight->intensity= .6;
	dLight->direction.set(0,.6,-.8);
	dLight->angleSubtended= .009;
	setOvercast(overcast);
	if (!overcast)
//		dLight->shadowSettings= vsg::HardShadows::create(2);
		dLight->shadowSettings= vsg::SoftShadows::create(2,.05);
//		dLight->shadowSettings= vsg::PercentageCloserSoftShadows::create(2);
	root->addChild(dLight);
	dirLight= dLight.get();
	if (!timeTable) {
		timeTable= new TimeTable();
		timeTable->addRow(timeTable->addStation("start"));
//		timeTable->setIgnoreOther(true);
	}
	for (auto t: trainList)
		listener.addTrain(t);
	listener.setGain(1);
	if (trainList.size()==0 && mstsRoute && mstsRoute->activityName.size()==0 &&
	  (!timeTable && timeTable->getNumTrains()))
		TSGuiData::instance().loadActivityList();
}

std::vector<vsg::dvec3> sunDirection;

void updateLightDirection()
{
	if (!mstsRoute || !timeTable)
		return;
	if (sunDirection.size() == 0) {
		double lat,lng;
		mstsRoute->xy2ll(0,0,&lat,&lng);
//		fprintf(stderr,"lat %f\n",lat);
		lat*= M_PI/180;
		double dec= 0; //day of year not known
		for (int i=0; i<13; i++) {
			int hr= i+6;
			auto z= sin(lat)*sin(dec) +
			  cos(lat)*cos(dec)*cos(hr*15*M_PI/180);
			auto y= (-sin(lat)*z - sin(dec)) / cos(lat);
			auto x= 1 - z*z - y*y;
			if (x <= 0)
				x= 0;
			else
				x= sqrt(x) * (hr>12?1:-1);
			sunDirection.push_back(vsg::dvec3(x,y,z));
//			fprintf(stderr,"sundir %d %d %lf %lf %lf\n",
//			  i,hr,x,y,z);
		}
	}
	auto h= simTime/3600;
	if (h<6 || h>18) {
//		fprintf(stderr,"lightdir %f\n",h);
		ambLight->intensity= .1;
		dirLight->intensity= 0;
	} else {
		int i= (int)floor(h-6);
		auto a= h-6-i;
		auto p= sunDirection[i+1]*a + sunDirection[i]*(1-a);
//		fprintf(stderr,"lightdir %f %d %f %f %f %f\n",
//		 h,i,a,p.x,p.y,p.z);
		dirLight->direction= p;
		auto z= fabs(p.z);
		if (z < .05) {
			ambLight->intensity= .1 + (maxALight-.1)*20*z;
			dirLight->intensity= maxDLight*20*z;
		} else {
			ambLight->intensity= maxALight;
			dirLight->intensity= maxDLight;;
		}
	}
}

void startSwitchAnimation(vsg::ref_ptr<vsg::AnimationManager> manager)
{
	for (auto i: trackMap) {
		for (auto v: i.second->vertexList) {
			if (v->type == Track::VT_SWITCH) {
				auto sw= (Track::SwVertex*)v;
				if (!sw->animation || sw->animation->active())
					continue;
				if (sw->edge2==sw->swEdges[sw->mainEdge] && sw->animation->time>.5) {
					sw->animation->speed= -.1;
					manager->play(sw->animation,sw->animation->time);
				}
				if (sw->edge2!=sw->swEdges[sw->mainEdge] && sw->animation->time<.5) {
					sw->animation->speed= .1;
					manager->play(sw->animation,sw->animation->time);
				}
			}
		}
	}
}

void startPanAnimation(vsg::ref_ptr<vsg::AnimationManager> manager)
{
	for (auto t: trainList) {
		for (auto car=t->firstCar; car; car=car->next) {
			for (int i=0; i<car->panAnimations.size(); i++) {
				auto anim= car->panAnimations[i];
				if (anim->active())
					continue;
				auto state= car->getAnimState(i+1);
				if (state==0 && anim->time>.5) {
					anim->speed= -.1;
					manager->play(anim,anim->time);
				}
				if (state==1 && anim->time<.5) {
					anim->speed= .1;
					manager->play(anim,anim->time);
				}
			}
		}
	}
}

void updateActivityEvents()
{
	if (!mstsRoute)
		return;
	for (auto i=mstsRoute->eventMap.begin(); i!=mstsRoute->eventMap.end(); i++) {
		auto event= i->second;
		if (event->time>0 && event->time<simTime) {
			TSGuiData::instance().displayMessage(event->message);
			mstsRoute->eventMap.erase(i);
			return;
		}
	}
	if (!myTrain)
		return;
	WLocation loc;
	myTrain->location.getWLocation(&loc);
	for (auto i=mstsRoute->eventMap.begin(); i!=mstsRoute->eventMap.end(); i++) {
		auto event= i->second;
		if (event->time>0)
			continue;
		auto dx= mstsRoute->convX(event->tx,event->x) - loc.coord[0];
		auto dy= mstsRoute->convZ(event->tz,event->z) - loc.coord[1];
		if (event->radius*event->radius < dx*dx+dy*dy)
			continue;
		if (event->onStop && myTrain->speed != 0)
			continue;
		TSGuiData::instance().displayMessage(event->message);
		mstsRoute->eventMap.erase(i);
		return;
	}
}

void placeExploreConsist(Train* train)
{
	auto ploc= myLookAt->center;
	auto aim= myLookAt->up;
	Track::Location tloc;
	findTrackLocation(ploc.x,ploc.y,ploc.z,&tloc);
	Track::Vertex* v= tloc.edge->v1;
	Track::Edge* e= tloc.edge;
	auto tdir= vsg::normalize(e->v2->location.coord - e->v1->location.coord);
	float dot= vsg::dot(aim,tdir);
	if (dot < 0)
		tloc.rev= 1;
	train->location= tloc;
	float len= 0;
	for (RailCarInst* car=train->firstCar; car!=NULL; car=car->next)
		len+= car->def->length;
	train->endLocation= train->location;
	train->endLocation.move(-len,1,0);
	float x= 0;
	for (RailCarInst* car=train->firstCar; car!=NULL; car=car->next) {
		car->setLocation(x-car->def->length/2,&train->location);
		x-= car->def->length;
	}
	train->setModelsOn();
	train->setHeadLight(false);
	trainList.push_back(train);
	train->setOccupied();
	listener.addTrain(train);
}

extern void updateModelBoardLights();

void updateSignals()
{
	for (int i=0; i<mstsSignals.size(); i++) {
		MSTSSignal* sig= mstsSignals[i];
		if (!sig->tile || !sig->tile->models || sig->tile->models->referenceCount()<2)
			continue;
		if (!sig->model || sig->model->referenceCount()<2)
			continue;
		auto newState= sig->units[0]->getIndication();
		if (newState == sig->prevState)
			continue;
		for (int j=0; j<sig->units.size(); j++) {
			if (!sig->units[j] || !sig->lightColors[j])
				continue;
			auto color= sig->units[j]->getColor(j);
			if (color == Signal::GREEN)
				sig->lightColors[j]->set(vsg::vec4(0,1,0,1));
			else if (color == Signal::YELLOW)
				sig->lightColors[j]->set(vsg::vec4(1,1,0,1));
			else
				sig->lightColors[j]->set(vsg::vec4(1,0,0,1));
			sig->lightColors[j]->dirty();
		}
		if (sig->animation) {
			for (auto& s: sig->animation->samplers) {
				auto ts= dynamic_cast<vsg::TransformSampler*>(s.get());
				auto mt= dynamic_cast<vsg::MatrixTransform*>(ts->object.get());
				for (int k=0; k<sig->units.size(); k++) {
					if (sig->transforms[k] == mt) {
						auto color= sig->units[k]->getColor(k);
						if (color == Signal::GREEN)
							s->update(1);
						else if (color == Signal::YELLOW)
							s->update(2);
						else
							s->update(0);
					}
				}
			}
		}
		sig->prevState= newState;
	}
}

void updateSim(double dt, vsg::ref_ptr<vsg::Group>& root, vsg::ref_ptr<vsg::Viewer>& viewer)
{
	if (trainList.size()>0 || (timeTable && timeTable->getNumTrains()>0)) {
		TSGuiData::instance().updateFPS(dt);
		if (timeMult > 0) {
			if (myTrain || !interlocking) {
				dt*= timeMult;
			} else {
				int nNear= 0;
				int nMoving= 0;
				for (int i=0; timeTable && i<timeTable->getNumTrains(); i++) {
					AITrain* train= (AITrain*) timeTable->getTrain(i);
					int r= train->getRow();
					if (!train->consist || r<0 || train->getActualAr(r)<0)
						continue;
					if (train->consist->distance(myLookAt->eye) < 500) {
						nNear++;
						if (train->consist->speed)
							nMoving++;
					}
				}
				if (nMoving>0 || simTime<ttoSim.waitTime)
					dt*= timeMult;
				else if (nNear > 0)
					dt*= 8;
				else
					dt*=32;
			}
			simTime+= dt;
			updateTrains(dt);
			ttoSim.processEvents(simTime);
			startSwitchAnimation(viewer->animationManager);
			startPanAnimation(viewer->animationManager);
			updateSignals();
			updateModelBoardLights();
			updateActivityEvents();
			updateLightDirection();
			if (mstsRoute && mstsRoute->skyBox)
				mstsRoute->skyBox->matrix= vsg::translate(myLookAt->eye);
			listener.setGain(1);
		} else {
			listener.setGain(0);
		}
	}
	if (mstsRoute && mstsRoute->activityName==" Explore") {
		if (TSGuiData::instance().selected==" Explore") {
			TSGuiData::instance().loadConsistList();
		} else if (mstsRoute->consistName.size()>0) {
			auto railCars= vsg::Group::create();
			mstsRoute->activityName.clear();
			auto i= mstsRoute->consistName.find("|");
			mstsRoute->consistName.erase(0,i+1);
			mstsRoute->consistName+= ".con";
			auto prevTrain= myTrain;
			auto prevRailCar= myRailCar;
			mstsRoute->loadActivity(railCars.get(),-1);
			auto newTrain= myTrain;
			if (prevTrain) {
				myTrain= prevTrain;
				myRailCar= prevRailCar;
			}
			mstsRoute->consistName.clear();
			if (!mstsRoute->skyBoxSwitch && mstsRoute->createSkyBox())
				railCars->addChild(mstsRoute->skyBoxSwitch);
			auto cr= viewer->compileManager->compile(railCars);
			updateViewer(*viewer,cr);
			root->addChild(railCars);
			placeExploreConsist(newTrain);
			if (newTrain == myTrain) {
				listener.setGain(1);
				mstsRoute->initSignals();
				ttoSim.init(false);
			}
		}
	} else if (mstsRoute && mstsRoute->activityName.size()>0) {
		static bool waitOneFrame= true;
		if (waitOneFrame) {
			waitOneFrame= false;
		} else {
			auto railCars= vsg::Group::create();
			mstsRoute->loadActivity(railCars.get(),-1);
			mstsRoute->activityName.clear();
			if (mstsRoute->createSkyBox())
				railCars->addChild(mstsRoute->skyBoxSwitch);
			setOvercast(mstsRoute->weather);
			auto cr= viewer->compileManager->compile(railCars);
			updateViewer(*viewer,cr);
			root->addChild(railCars);
			mstsRoute->initSignals();
			ttoSim.init(false);
			for (auto t: trainList)
				listener.addTrain(t);
			listener.setGain(1);
			if (interlocking)
				timeMult= 0;
		}
	} else if (!mstsRoute && !TSGuiData::instance().showSelect && TSGuiData::instance().selected.find(".tdb")) {
		auto options= vsg::Options::create();
		options->add(MstsRouteReader::create());
		options->add(MstsTerrainReader::create());
		options->setObject("gltf::Builder",GltfBuilder::create());
		vsg::Path filename= TSGuiData::instance().selected;
		auto object= vsg::read(filename, options);
		if (auto node= object.cast<vsg::Node>()) {
			auto cr= viewer->compileManager->compile(node);
			updateViewer(*viewer,cr);
			root->addChild(node);
		}
		if (mstsRoute)
			TSGuiData::instance().loadActivityList();
		if (mstsRoute && !overcast)
			mstsRoute->skyImage= "daysky.ace";
	}
}

int main(int argc, char** argv)
{
	auto options= vsg::Options::create();
	auto windowTraits= vsg::WindowTraits::create();
	windowTraits->windowTitle= "VSG Train Simulator";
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
	vsg::Logger::instance()->level= vsg::Logger::LOGGER_OFF;
	if (arguments.read({"--shadows", "-s"})) {
		overcast= false;
		auto df= vsg::DeviceFeatures::create();
		windowTraits->deviceFeatures= df;
		df->get().samplerAnisotropy= VK_TRUE;
		df->get().depthClamp= VK_TRUE;
	}

	auto scene= vsg::Group::create();
	listener.init();
	vsg::dvec3 startLocation;
	while (argc>1 && argv[1][0]=='-') {
		argv++;
		argc--;
	}
	if (argc>1) {
		const char* fname= argv[1];
		argc--;
		argv++;
		startLocation= parseFile(fname,scene,argc,argv);
		if (mstsRoute && !overcast) {
			mstsRoute->skyImage= "daysky.ace";
			if (mstsRoute->createSkyBox())
				scene->addChild(mstsRoute->skyBoxSwitch);
		}
	}
	if (scene->children.empty())
		TSGuiData::instance().loadRouteList();
	initSim(scene);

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

	double radius= 20000;
	if (mstsRoute) {
		vsg::ComputeBounds computeBounds;
		scene->accept(computeBounds);
		auto size= computeBounds.bounds.max-computeBounds.bounds.min;
		radius= vsg::length(size)*0.6;
	}
	double nearFarRatio= 0.0001;
	auto lookAt= vsg::LookAt::create(startLocation+vsg::dvec3(0,0,2*radius),startLocation,vsg::dvec3(0,1,0));
	vsg::ref_ptr<vsg::ProjectionMatrix> perspective;
	perspective= vsg::Perspective::create(30.0,
	  static_cast<double>(window->extent2D().width) /
	  static_cast<double>(window->extent2D().height),
	  nearFarRatio*radius, radius * 4.5);
	auto camera= vsg::Camera::create(perspective, lookAt,
	  vsg::ViewportState::create(window->extent2D()));

	viewer->addEventHandler(vsg::CloseHandler::create(viewer));
	viewer->addEventHandler(vsg::WindowResizeHandler::create());
        viewer->addEventHandler(vsgImGui::SendEventsToImGui::create());
	viewer->addEventHandler(CameraController::create(camera,scene));
	viewer->addEventHandler(TrainController::create());

        auto commandGraph= vsg::CommandGraph::create(window);
        auto renderGraph= vsg::RenderGraph::create(window);
        commandGraph->addChild(renderGraph);
        auto view= vsg::View::create(camera);
	view->viewDependentState->maxShadowDistance= 800;
	view->viewDependentState->shadowMapBias= .005;
	view->viewDependentState->lambda= .8;
        view->addChild(scene);
        renderGraph->addChild(view);
	renderGraph->setClearValues(vsg::vec4(.4,.4,.4,1));
        auto renderImGui= vsgImGui::RenderImGui::create(window, TSGui::create());
        renderGraph->addChild(renderImGui);
	viewer->assignRecordAndSubmitTaskAndPresentation({commandGraph});
	viewer->compile();
#if 1
	for (auto& task: viewer->recordAndSubmitTasks) {
		if (task->databasePager) {
			task->databasePager->
			  targetMaxNumPagedLODWithHighResSubgraphs= 50;
		}
	}
#endif

	auto prevTime= std::chrono::system_clock::now();
	while (viewer->advanceToNextFrame()) {
		viewer->handleEvents();
		viewer->update();
		viewer->recordAndSubmit();
		viewer->present();
		auto now= std::chrono::system_clock::now();
		double dt= std::chrono::duration<double,std::chrono::seconds::period>(now-prevTime).count();
		prevTime= now;
		updateSim(dt,scene,viewer);
	}
	return 0;
}
