//	rail car data and movement code
//
/*
Copyright © 2021 Doug Jones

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
#include <iostream>

#include <string>

using namespace std;

#include "track.h"
#include "train.h"
#include "animation.h"
#include "railcar.h"
#include "mstsroute.h"
#include "mstsace.h"
#include "mstsshape.h"
#include "smoke.h"

RailCarDefMap railCarDefMap;

RailCarDef* findRailCarDef(string name, bool random)
{
	RailCarDefMap::iterator i= railCarDefMap.find(name);
	if (i != railCarDefMap.end())
		return i->second;
	if (!random)
		return NULL;
	int n= (int)(railCarDefMap.size()*drand48());
//	fprintf(stderr,"find random car %d %d\n",n,(int)railCarDefMap.size());
	for (i=railCarDefMap.begin(); i!=railCarDefMap.end(); i++) {
		if (n-- <= 0)
			return i->second;
	}
//	fprintf(stderr,"no random car\n");
	return NULL;
}

RailCarDef::RailCarDef()
{
	axles= 4;
	reverseWheelRotation= false;
	mass0= 30;
	mass1= 30;
	mass2= 3;
	drag0a= 6.3743;
	drag0b= 128.998;
	drag1= .49358;
	drag2= .11979;
	drag2a= .57501;
	area= 9;
	width= 3;
	length= 12;
	offset= 0;
	maxBForce= 0;
	engine= NULL;
	maxSlack= .1;
	couplerGap= .02;
	brakeValve= "K";
	maxEqRes= 70;
	nInst= 0;
};

void RailCarDef::copy(RailCarDef* other)
{
	axles= other->axles;
	mass0= other->mass0;
	mass1= other->mass1;
	mass2= other->mass2;
	drag0a= other->drag0a;
	drag0b= other->drag0b;
	drag1= other->drag1;
	drag2= other->drag2;
	drag2a= other->drag2a;
	area= other->area;
	width= other->width;
	length= other->length;
	offset= other->offset;
	maxBForce= other->maxBForce;
	maxSlack= other->maxSlack;
	couplerGap= other->couplerGap;
	engine= other->engine;
	for (int i=0; i<other->inside.size(); i++)
		inside.push_back(other->inside[i]);
	for (int i=0; i<other->parts.size(); i++)
		parts.push_back(other->parts[i]);
	soundFile= other->soundFile;
	brakeValve= other->brakeValve;
}

void RailCarDef::copyWheels(RailCarDef* other)
{
//	fprintf(stderr,"copywheels %p %p\n",this,other);
	for (int i=0; i<axles; i++) {
		int j= parts[i].parent;
//		fprintf(stderr," %d %p %f %f %f %f\n",
//		  i,parts[i].model,parts[i].zoffset,other->parts[i].zoffset,
//		  parts[i].xoffset,other->parts[i].xoffset);
//		parts[i].model= other->parts[i].model;
		parts[i].zoffset= other->parts[i].zoffset;
		float dx= parts[j].xoffset-parts[i].xoffset;
		float odx= other->parts[j].xoffset-other->parts[i].xoffset;
//		fprintf(stderr,"   %f %f\n",dx,odx);
		parts[i].xoffset+= dx-odx;
//		fprintf(stderr," %d %p %f %f\n",
//		  i,parts[i].model,parts[i].zoffset,parts[i].xoffset);
	}
	for (int i=0; i<axles; i++) {
		int j= parts[i].parent;
//		fprintf(stderr," %d %p %f %f\n",
//		  j,parts[j].model,parts[j].zoffset,parts[j].xoffset);
//		parts[j].model= other->parts[j].model;
		parts[j].zoffset= other->parts[j].zoffset;
//		parts[j].xoffset= other->parts[j].xoffset;
//		fprintf(stderr," %d %p %f %f\n",
//		  j,parts[j].model,parts[j].zoffset,parts[j].xoffset);
	}
}

vsg::ref_ptr<vsg::TransformKeyframes> getWheelKeyframes()
{
	auto keyframes= vsg::TransformKeyframes::create();
	for (int i=0; i<=16; i++) {
		double time= i/16.;
		auto r= vsg::dquat(time*2*M_PI,vsg::dvec3(1,0,0));
		keyframes->rotations.push_back(vsg::time_dquat{time,r});
	}
	return keyframes;
}

vsg::ref_ptr<vsg::TransformKeyframes> getBogieKeyframes()
{
	auto keyframes= vsg::TransformKeyframes::create();
	for (int i=-1; i<=1; i++) {
		double time= i*M_PI/8;
		auto r= vsg::dquat(time,vsg::dvec3(0,1,0));
		keyframes->rotations.push_back(vsg::time_dquat{time,r});
	}
	return keyframes;
}

//	creates an instance of a rail car
RailCarInst::RailCarInst(RailCarDef* def, vsg::Group* group, float maxEqRes,
  std::string brakeValve)
{
	def->nInst++;
	modelSw= vsg::Switch::create();
	group->addChild(modelSw);
	this->def= def;
	engine= NULL;
	if (def->engine)
		engine= def->engine->copy();
	float maxr= 0;
	mainWheel= 0;
	for (int i=0; i<def->axles; i++) {
		float r= def->parts[i].zoffset;
		if (maxr < r) {
			maxr= r;
			mainWheel= i;
		}
	}
	animState= 0;
	for (int i=0; i<def->parts.size(); i++) {
		if (i < def->axles) {
			float r= def->parts[i].zoffset;
			if (r > .99*maxr)
				r= maxr;
			wheels.push_back(RailCarWheel(r,def->reverseWheelRotation));
		}
		linReg.push_back(new LinReg);
		partSamplers.push_back({});
	}
	auto& topPart= def->parts[def->parts.size()-1];
	model= vsg::MatrixTransform::create();
	modelSw->addChild(true,model);
	auto duplicate= new vsg::Duplicate;
	vsg::CopyOp copyop;
	copyop.duplicate= duplicate;
	if (def->nInst > 1) {
		for (auto mt: def->animatedTransforms)
			duplicate->insert(mt);
		duplicate->insert(topPart.model);
		for (auto i=def->headlights.begin(); i!=def->headlights.end(); i++)
			if (i->lightSwitch)
				duplicate->insert(i->lightSwitch);
		for (int i=0; i<def->lights.size(); i++)
			duplicate->insert(def->lights[i].get());
		auto clone= copyop(topPart.model);
		model->addChild(clone);
		for (auto i=def->headlights.begin(); i!=def->headlights.end(); i++) {
			if (!i->lightSwitch)
				continue;
			auto dup= duplicate->find(i->lightSwitch);
			if (dup == duplicate->end())
				headlights.push_back(i->lightSwitch);
			else if (auto sw= dynamic_cast<vsg::Switch*>(dup->second.get()); sw)
				headlights.push_back(vsg::ref_ptr(sw));
			else
				headlights.push_back(i->lightSwitch);
		}
		for (int i=0; i<def->lights.size(); i++) {
			auto dup= duplicate->find(def->lights[i].get());
			if (dup == duplicate->end())
				lights.push_back(def->lights[i]);
			else if (auto lp= dynamic_cast<vsg::Light*>(dup->second.get()); lp)
				lights.push_back(vsg::ref_ptr(lp));
			else
				lights.push_back(def->lights[i]);
		}
		for (int i=0; i<def->panAnimations.size(); i++) {
			auto anim= TwoStateAnimation::create();
			for (auto sampler1:def->panAnimations[i]->samplers) {
				if (auto tsSampler= dynamic_cast<vsg::TransformSampler*>(sampler1.get())) {
					auto sampler2= vsg::TransformSampler::create();
					sampler2->position= tsSampler->position;
					sampler2->rotation= tsSampler->rotation;
					sampler2->scale= tsSampler->scale;
					sampler2->keyframes= tsSampler->keyframes;
					auto dup= duplicate->find(tsSampler->object);
					if (dup == duplicate->end())
						sampler2->object= tsSampler->object;
					else
						sampler2->object= dup->second;
					anim->samplers.push_back(sampler2);
				}
			}
			panAnimations.push_back(anim);
		}
		if (def->rodAnimation) {
			rodAnimation= vsg::Animation::create();
			for (auto sampler1: def->rodAnimation->samplers) {
				if (auto tsSampler= dynamic_cast<vsg::TransformSampler*>(sampler1.get())) {
					auto sampler2= vsg::TransformSampler::create();
					sampler2->position= tsSampler->position;
					sampler2->rotation= tsSampler->rotation;
					sampler2->scale= tsSampler->scale;
					sampler2->keyframes= tsSampler->keyframes;
					auto dup= duplicate->find(tsSampler->object);
					if (dup == duplicate->end())
						sampler2->object= tsSampler->object;
					else
						sampler2->object= dup->second;
					rodAnimation->samplers.push_back(sampler2);
				}
			}
		}
	} else {
		model->addChild(topPart.model);
		for (auto i=def->headlights.begin(); i!=def->headlights.end(); i++)
			if (i->lightSwitch)
				headlights.push_back(i->lightSwitch);
		for (int i=0; i<def->lights.size(); i++)
			lights.push_back(def->lights[i]);
		for (int i=0; i<def->panAnimations.size(); i++)
			panAnimations.push_back(def->panAnimations[i]);
		if (def->rodAnimation)
			rodAnimation= def->rodAnimation;
	}
	for (int i=0; i<panAnimations.size(); i++) {
		for (auto s:panAnimations[i]->samplers) {
			s->update(0);
		}
	}
	for (int i=0; i<def->parts.size()-1; i++) {
		if (auto mt= dynamic_cast<vsg::MatrixTransform*>(def->parts[i].model.get())) {
			auto sampler= vsg::TransformSampler::create();
			vsg::decompose(mt->matrix,sampler->position,sampler->rotation,sampler->scale);
			auto dup= duplicate->find(mt);
			if (dup == duplicate->end())
				sampler->object= mt;
			else
				sampler->object= dup->second;
			partSamplers[i]= sampler;
			if (i < wheels.size())
				sampler->keyframes= getWheelKeyframes();
			else
				sampler->keyframes= getBogieKeyframes();
		}
	}
	setLoad(0);
	grade= 0;
	curvature= 0;
	speed= 0;
	force= 0;
	slack= 0;
	maxSlack= def->maxSlack;
	couplerState[0]= couplerState[1]= 0;
	next= NULL;
	prev= NULL;
	rev= 0;
	handBControl= 0;
	if (maxEqRes == 0)
		maxEqRes= def->maxEqRes;
	airBrake= AirBrake::create(def->engine,maxEqRes,
	  def->brakeValve!=""?def->brakeValve:brakeValve);
	distance= 0;
	waybill= NULL;
	addSmoke();
}

RailCarInst::~RailCarInst()
{
	if (waybill)
		delete waybill;
}

//	sets a rail cars location by setting the location of each wheelset
void RailCarInst::setLocation(float offset, Track::Location* location)
{
	float s= rev ? -1 : 1;
	offset+= -s*def->offset;
	int n= 0;
	for (int i=0; i<wheels.size(); i++) {
		Track::Location loc= *location;
		loc.move(offset+s*def->parts[i].xoffset,0,0);
		wheels[n].location= loc;
		n++;
	}
}

//	linear regression used to convert wheelset locations up to higher parts
void RailCarInst::LinReg::init()
{
	sw= 0;
	so= 0;
	soo= 0;
	sx= 0;
	sxo= 0;
	sy= 0;
	syo= 0;
	sz= 0;
	szo= 0;
	up[0]= up[1]= up[2]= 0;
}

void RailCarInst::LinReg::sum(double w, double o, double x, double y, double z,
  vsg::vec3& u)
{
	sw+= w;
	so+= w*o;
	soo+= w*o*o;
	sx+= w*x;
	sxo+= w*x*o;
	sy+= w*y;
	syo+= w*y*o;
	sz+= w*z;
	szo+= w*z*o;
	up[0]+= w*u[0];
	up[1]+= w*u[1];
	up[2]+= w*u[2];
}

void RailCarInst::LinReg::calc()
{
	double d= sw*soo - so*so;
	if (d > 1e-5) {
		ax= (soo*sx-so*sxo)/d;
		ay= (soo*sy-so*syo)/d;
		az= (soo*sz-so*szo)/d;
		bx= (sw*sxo-so*sx)/d;
		by= (sw*syo-so*sy)/d;
		bz= (sw*szo-so*sz)/d;
	} else {
		ax= sx/sw;
		ay= sy/sw;
		az= sz/sw;
		bx= 0;
		by= 0;
		bz= 0;
	}
	up[0]/= sw;
	up[1]/= sw;
	up[2]/= sw;
}

//	moves a rail car the specified distance
//	also adjusts all the parts to follow the wheelset locations
void RailCarInst::move(float distance)
{
	this->distance+= distance;
	if (next != NULL)
		slack+= distance;
	if (prev != NULL)
		prev->slack-= distance;
	grade= 0;
	curvature= 0;
	int n= wheels.size();
	for (int i=n; i<def->parts.size(); i++)
		linReg[i]->init();
	for (int i=0; i<n; i++) {
		wheels[i].move(distance,rev);
		grade+= wheels[i].location.grade();
		curvature+= wheels[i].location.curvature();
		WLocation wloc;
		wheels[i].location.getWLocation(&wloc);
		LinReg* lr= linReg[i];
		RailCarPart& part= def->parts[i];
		lr->ax= wloc.coord[0];
		lr->ay= wloc.coord[1];
		lr->az= wloc.coord[2];
		lr->up= wloc.up;
		if (part.parent >= 0)
			linReg[part.parent]->sum(1,part.xoffset,
			  wloc.coord[0],wloc.coord[1],wloc.coord[2],wloc.up);
	}
	grade/= n;
	curvature/= n;
	int m= 0;
	for (int i=n; i<def->parts.size(); i++) {
		LinReg* lr= linReg[i];
		if (lr->sw < 1.5) {
			m++;
			continue;
		}
		lr->calc();
		RailCarPart& part= def->parts[i];
		if (part.parent >= 0)
			linReg[part.parent]->sum(1,part.xoffset,
			  lr->ax+part.xoffset*lr->bx,
			  lr->ay+part.xoffset*lr->by,
			  lr->az+part.xoffset*lr->bz,lr->up);
	}
	if (m > 0) {
		for (int i=def->parts.size()-1; i>=n; i--) {
			LinReg* lr= linReg[i];
			if (lr->sw > 1.5)
				continue;
			RailCarPart& part= def->parts[i];
			if (part.parent < 0)
				continue;
			LinReg* plr= linReg[part.parent];
			lr->sum(1,part.xoffset,
			  plr->ax+part.xoffset*plr->bx,
			  plr->ay+part.xoffset*plr->by,
			  plr->az+part.xoffset*plr->bz,plr->up);
			lr->calc();
		}
	}
	int i=def->parts.size()-1;
	LinReg* lr= linReg[i];
	RailCarPart& part= def->parts[i];
	vsg::vec3 fwd= vsg::normalize(vsg::vec3(lr->bx,lr->by,lr->bz));
	vsg::vec3 side= vsg::normalize(vsg::cross(lr->up,fwd));
	vsg::vec3 up= vsg::cross(fwd,side);
//		if (n>4) {
//		fprintf(stderr,"%d\n",i);
//		fprintf(stderr,"lrup %f %f %f\n",lr->up[0],lr->up[1],lr->up[2]);
//		fprintf(stderr,"fwd %f %f %f\n",fwd[0],fwd[1],fwd[2]);
//		fprintf(stderr,"oldside %f %f %d\n",-lr->by,lr->bx,0);
//		fprintf(stderr,"side %f %f %f\n",side[0],side[1],side[2]);
//		}
//		fprintf(stderr,"up %f %f %f\n",up[0],up[1],up[2]);
	float xo= part.xoffset;
	float zo= part.zoffset;
	model->matrix= vsg::dmat4(
	  fwd[0],fwd[1],fwd[2],0,
	  side[0],side[1],side[2],0,
	  up[0],up[1],up[2],0,
	  lr->ax+xo*lr->bx,//+xo*lr->bz,
	  lr->ay+xo*lr->by,
	  lr->az+zo*up[0]+zo*up[2]+xo*lr->bz,1);
	if (engine) {
		for (vector<RailCarSmoke>::iterator i=def->smoke.begin();
		  i!=def->smoke.end(); ++i) {
#if 0
			if (i->shooter && i->counter) {
				float speed= i->minSpeed +
				  (i->maxSpeed-i->minSpeed)*
				  engine->getSmokeSpeed();
				float rate= i->minRate +
				  (i->maxRate-i->minRate)*
				  engine->getSmokeRate();
				i->shooter->setInitialSpeedRange(speed,speed+1);
				i->counter->setRateRange(rate,rate+10);
			}
#endif
		}
	}
	if (rodAnimation) {
		float state= 1-std::fmod(getMainWheelState(),1);
		for (auto& s: rodAnimation->samplers) {
			s->update(state);
		}
	}
	for (int i=0; i<wheels.size(); i++) {
		if (partSamplers[i])
			partSamplers[i]->update(1-std::fmod(wheels[i].state,1));
	}
	for (int i=wheels.size(); i<def->parts.size()-1; i++) {
		RailCarPart& part= def->parts[i];
		if (!partSamplers[i] || part.parent<0)
			continue;
		LinReg* lr= linReg[i];
		LinReg* plr= linReg[part.parent];
		auto fwd= vsg::dvec3(lr->bx,lr->by,0);
		auto len= vsg::length(fwd);
		if (len < 1e-5) {
			partSamplers[i]->update(0);
		} else {
			fwd/= len;
			auto pfwd= vsg::normalize(vsg::dvec3(plr->bx,plr->by,0));
			auto dot= vsg::dot(fwd,pfwd);
			auto angle= dot<1 ? acos(dot) : 0;
			if (vsg::cross(fwd,pfwd).z < 0)
				angle*= -1;
			partSamplers[i]->update(angle);
		}
	}
}

RailCarWheel::RailCarWheel(float radius, bool rev)
{
	state= 0;
	mult= 1./(2.*3.14159*radius);
	if (rev)
		mult*= -1;
}

//	moves a rail cars wheel and adjusts its angle
void RailCarWheel::move(float distance, int rev)
{
	location.move(distance,0,0);
	if (rev)
		state+= mult*distance;
	else
		state-= mult*distance;
	if (state >= 1) {
		int i= (int)state;
		state-= i;
	}
	if (state < 0) {
		int i= (int)(-state);
		state+= i+1;
	}
}

#if 0
float RailCarInst::calcBrakes(float dt, int n)
{
	if (linePres < auxResPres-1)
		tripleValveState= TVS_APPLY;
	else if (linePres > auxResPres+1)
		tripleValveState= TVS_RELEASE;
	else if (tripleValveState==TVS_APPLY && linePres>=auxResPres)
		tripleValveState= TVS_LAP;
	else if (tripleValveState==TVS_RELEASE && linePres<=auxResPres)
		tripleValveState= TVS_LAP;
//	fprintf(stderr," %d %f %f %f\n",tripleValveState,
//	  linePres,auxResPres,cylPres);
	if (tripleValveState == TVS_APPLY) {
		float dp= .015*dt*(auxResPres-cylPres);
		if (dp > auxResPres-linePres) {
			dp= auxResPres-linePres;
			tripleValveState= TVS_LAP;
		}
		if (3.5*dp > auxResPres-cylPres)
			dp= (auxResPres-cylPres)/3.5;
		auxResPres-= dp;
		cylPres+= 2.5*dp;
	}
	if (tripleValveState == TVS_RELEASE) {
		RetainerData& rd= def->retainerData[retainerControl];
		if (cylPres > rd.pressure) {
			cylPres-= dt*rd.rate*cylPres;
			if (cylPres < rd.pressure)
				cylPres= rd.pressure;
		}
		float dp= dt*.015*(linePres-auxResPres);
		if (linePres-auxResPres < .1) {
			dp= linePres-auxResPres;
			tripleValveState= TVS_LAP;
		}
		auxResPres+= dp;
		return dp*2440;
	}
	return 0;
}
#endif

//	calculates total force acting on car except for couple forces
void RailCarInst::calcForce(float tControl, float dControl, float engBMult,
  float dt)
{
	float bMult= 0;
	if (airBrake != NULL)
		bMult= airBrake->getForceMult();
	if (bMult < handBControl)
		bMult= handBControl;
	float s= speed>0 ? speed : -speed;
	float drag2= ((speed>0 && prev==NULL) || (speed<0 && next==NULL)) ?
	  def->drag2a : def->drag2;
	drag= bMult*def->maxBForce + drag0 + s*(drag1 + def->area*drag2*s);
	if (s < 7.5)
		drag+= bMult*def->maxBForce*.2*(7.5-s);
	force= 0;
	if (engine) {
		force= engine->getForce(tControl,dControl,this,dt);
		if (engBMult > bMult)
			drag+= (engBMult-bMult)*def->maxBForce;
	}
	force+= 9.8*mass*grade;
	drag+= .0004*9.8*mass*curvature;
//	fprintf(stderr,"%f %f %f\n",force,drag,force-drag);
	if (speed > 0)
		force-= drag;
	else if (speed < 0)
		force+= drag;
	else if (force > drag)
		force-= drag;
	else if (force < -drag)
		force+= drag;
	else
		force= 0;
}

//	adjusts the mass to set the fraction of load to f
void RailCarInst::setLoad(float f)
{
	mass= f*def->mass1 + (1-f)*def->mass0;
	massInv= 1/(mass+def->mass2);
	drag0= .001*mass*def->drag0a + def->axles*def->drag0b;
	drag1= .001*mass*def->drag1;
//	fprintf(stderr,"%s %.2f %.0f %.0f %.0f %f %f\n",def->name.c_str(),
//	  f,def->mass0,def->mass1,mass,drag0,drag1);
}

//	adds a waybill to the car
//	These are like the f7 car numbers in MSTS except that they show
//	the car's destination
void RailCarInst::addWaybill(string& dest, float r, float g, float b, int p)
{
	if (waybill)
		return;
	waybill= new Waybill;
	waybill->destination= dest;
	waybill->color= vsg::vec3(r,g,b);
	waybill->label= new vsg::Switch();
	waybill->priority= p;
	auto layout= vsg::StandardLayout::create();
	layout->horizontalAlignment= vsg::StandardLayout::CENTER_ALIGNMENT;
	layout->glyphLayout= vsg::StandardLayout::LEFT_TO_RIGHT_LAYOUT;
	layout->position= vsg::vec3(0,0,4.5);
	layout->horizontal= vsg::vec3(.6,0,0);
	layout->vertical= vsg::vec3(0,.6,0);
	layout->color= vsg::vec4(r,g,b,1);
	layout->billboard= true;
	auto text= vsg::Text::create();
	text->font= mstsRoute->font;
	text->text= vsg::stringValue::create(dest);
	text->layout= layout;
	text->setup(0,mstsRoute->vsgOptions);
	waybill->label->addChild(false,text);
	model->addChild(waybill->label);
}

vsg::ref_ptr<vsg::ShaderSet> smokeShaderSet(vsg::ref_ptr<vsg::Options> options);

void RailCarInst::addSmoke()
{
	if (!mstsRoute)
		return;
	for (vector<RailCarSmoke>::iterator i=def->smoke.begin(); i!=def->smoke.end(); ++i) {
		fprintf(stderr,"addSmoke %f %f %f\n",
		  i->position[0],i->position[1],i->position[2]);
		auto smokeModel= SmokeModel::create(50,i->size,getMainWheelRadius()*M_PI/2);
		auto mt= vsg::MatrixTransform::create();
		mt->matrix= vsg::translate(i->position);
		mt->addChild(smokeModel);
		model->addChild(mt);
		smoke.push_back(smokeModel);
	}
}

void RailCarInst::updateSmoke(float dt)
{
	if (!engine || dt==0)
		return;
	for (int i=0; i<smoke.size(); i++)
		smoke[i]->update(dt,dt*speed,0,engine->getSmokeSpeed());
}

#if 0
void HeadLightVisitor::apply(osg::Node& node)
{
	osgSim::LightPointNode* lpn=
	  dynamic_cast<osgSim::LightPointNode*> (&node);
	if (lpn != NULL) {
		osgSim::LightPointNode::LightPointList& lplist=
		  lpn->getLightPointList();
		list<HeadLight>::iterator j= model->headlights.begin();
		for (osgSim::LightPointNode::LightPointList::iterator
		  i=lplist.begin(); i!=lplist.end(); ++i) {
			if (j->unit == unit) {
				i->_on= on;
				if (rev)
					i->_position= osg::Vec3d(
					  i->_position[0],
					  i->_position[1],
					  -i->_position[2]);
			}
			j++;
			if (j == model->headlights.end())
				break;
		}
	}
	traverse(node);
}
#endif

void RailCarInst::setHeadLight(int unit, bool rev, bool on)
{
//	std::cerr<<"setheadlight "<<unit<<" "<<rev<<" "<<on<<" "<<def->headlights.size()<<" "<<lights.size()<<"\n";
	auto i= def->headlights.begin();
	for (int j=0; j<headlights.size(); j++) {
		if (i->unit == unit)
			headlights[j]->setAllChildren(on);
		i++;
	}
	for (int j=0; j<lights.size(); j++) {
		if (on && lights[j]->intensity<.001)
			lights[j]->intensity*= 1e10;
		if (!on && lights[j]->intensity>.001)
			lights[j]->intensity*= 1e-10;
	}
}

struct FindWheelsVisitor : public vsg::Inherit<vsg::Visitor, FindWheelsVisitor>
{
	std::vector<vsg::dmat4> stack;
	std::vector<RailCarPart> wheels;
	std::vector<RailCarPart> bogies;
	std::vector<vsg::Light*> lights;
	int parent= 0;
	FindWheelsVisitor() {
	}
	void printExtras(vsg::Object* extras) {
		return;
		std::cerr<<"  extras "<<extras<<"\n";
		if (extras->getAuxiliary()) {
			for (auto i: extras->getAuxiliary()->userObjects) {
				std:cerr<<"   "<<i.first<<"\n";
			}
		}
		vsg::AsciiOutput out(std::cerr);
		out.writeObject("extras",extras);
	}
	void apply(vsg::Object& o) override {
		if (auto extras= o.getObject("extras")) {
//			std::cerr<<"object "<<&o<<" "<<o.className()<<"\n";
			printExtras(extras);
		}
		o.traverse(*this);
	}
	void apply(vsg::Light& light) override {
		std::cerr<<"light "<<light.name<<" "<<light.intensity<<"\n";
		light.intensity*= 1e-10;
		if (auto extras= light.getObject("extras"))
			printExtras(extras);
		lights.push_back(&light);
	}
	void apply(vsg::Animation& anim) override {
//		std::cerr<<"animation "<<anim.name<<"\n";
		if (auto extras= anim.getObject("extras"))
			printExtras(extras);
	}
	void apply(vsg::MatrixTransform& mt) override {
		if (stack.empty())
			stack.push_back(mt.matrix);
		else
			stack.push_back(stack.back()*mt.matrix);
		int prevParent= parent;
		if (auto obj= mt.getObject("extras")) {
			std::string name;
			if (obj->getValue("OPENRAILS_animation_name",name)) {
//				std::cerr<<"  OR animation name "<<name<<"\n";
				auto& mat= stack.back();
				RailCarPart part(parent,mat[3][1],mat[3][2]);
				part.model= &mt;
				if (name.substr(0,6) == "WHEELS") {
					wheels.push_back(part);
				} else if (name.substr(0,5) == "BOGIE") {
					bogies.push_back(part);
					parent= bogies.size();
				}
			}
		}
		mt.traverse(*this);
		parent= prevParent;
		stack.pop_back();
	}
};

void RailCarDef::setModel(vsg::ref_ptr<vsg::Node> node, vsg::ref_ptr<vsg::Options> vsgOptions)
{
	if (!node)
		return;
	FindWheelsVisitor fwv;
	node->accept(fwv);
	auto nw= fwv.wheels.size();
	auto nb= fwv.bogies.size();
	axles= nw;
	reverseWheelRotation= true;
	for (int i=0; i<nw; i++) {
		auto& wheel= fwv.wheels[i];
		if (wheel.parent == 0)
			wheel.parent= nw+nb;
		else
			wheel.parent+= nw-1;
		parts.push_back(wheel);
	}
	for (int i=0; i<nb; i++) {
		auto& bogie= fwv.bogies[i];
		if (bogie.parent == 0)
			bogie.parent= nw+nb;
		else
			bogie.parent+= nw-1;
		parts.push_back(bogie);
	}
	parts.push_back(RailCarPart(-1,0,0));
	auto mt1= vsg::MatrixTransform::create();
	mt1->matrix= vsg::dmat4(-1,0,0,0, 0,0,-1,0, 0,1,0,0, 0,0,0,1);
	mt1->addChild(node);
	auto mt2= vsg::MatrixTransform::create();
	mt2->matrix= vsg::dmat4(0,-1,0,0, 0,0,1,0, 1,0,0,0, 0,0,0,1);
	mt2->addChild(mt1);
	parts[parts.size()-1].model= mt2;
//	for (int i=0; i<parts.size(); i++) {
//		auto part= parts[i];
//		std::cerr<<"part "<<i<<" "<<part.parent<<" "<<part.xoffset<<" "<<part.zoffset<<" "<<part.model<<"\n";
//	}
	for (auto l: fwv.lights)
		lights.push_back(vsg::ref_ptr(l));
	addLightModels(vsgOptions);
}

void RailCarDef::addLightModels(vsg::ref_ptr<vsg::Options> vsgOptions)
{
	if (headlights.size() == 0)
		return;
	auto mt= (vsg::MatrixTransform*)parts[parts.size()-1].model.get();
	for (list<HeadLight>::iterator j=headlights.begin(); j!=headlights.end(); j++) {
		auto position= vsg::vec3(j->x,j->y,j->z+(j->z>0?.005:-.005));
		auto color= vsg::vec4(((j->color>>16)&0xff)/255.,
		  ((j->color>>8)&0xff)/255.,(j->color&0xff)/255.,
		  ((j->color>>24)&0xff)/255.);
		float radius= j->radius>.5?.2*j->radius:.4*j->radius;
		if (j->unit==2 && radius>.15)
			radius= .15;
		else if (j->unit!=2 && radius>.06)
			radius= .06;
//		cerr<<"light "<<j->unit<<" "<<j->radius<<" "<<radius<<" "<<j->x<<" "<<j->y<<" "<<j->z<<"\n";
		auto light= createLightPoint(position,color,radius,vsgOptions);
		auto sw= vsg::Switch::create();
		sw->addChild(false,light);
		mt->addChild(sw);
		j->lightSwitch= sw;
	}
}
