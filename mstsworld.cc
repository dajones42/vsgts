//	code for loading MSTS world files
//
/*
Copyright © 2021,2025 Doug Jones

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
#include <vector>
using namespace std;

#include "mstsroute.h"
#include "mstsace.h"
#include "mstsfile.h"
#include "mstsbfile.h"
#include "mstsshape.h"
#include "trackshape.h"
#include "animation.h"
#include "signal.h"
#include "camerac.h"
#include "shaders.h"

extern string fixFilenameCase(string);

//	loads the models for a tile
void MSTSRoute::loadModels(Tile* tile)
{
	if (tile->models)
		return;
	scoped_lock lock {loadMutex};
	tile->models= vsg::Group::create();
	auto noShadowModels= vsg::Group::create();
	auto noShadowSwitch= vsg::Switch::create();
	tile->models->addChild(noShadowSwitch);
	noShadowSwitch->addChild((vsg::Mask)0x2,noShadowModels);
	float x0= 2048*(float)(tile->x-centerTX);
	float z0= 2048*(float)(tile->z-centerTZ);
//	map<long,int> flagCount;
	char buf[100];
	sprintf(buf,"w%+6.6d%+6.6d.w",tile->x,tile->z);
	string path= worldDir+dirSep+buf;
//	fprintf(stderr,"loadModels from %s %f %f\n",path.c_str(),x0-myLookAt->eye.x,z0-myLookAt->eye.y);
	if (readBinWFile(path.c_str(),tile,x0,z0) == 0) {
	try {
		MSTSFile file;
		file.readFile(path.c_str());
//		fprintf(stderr,"file read\n");
		MSTSFileNode* wf= file.find("Tr_Worldfile");
		if (!wf) {
			fprintf(stderr,"%s not a MSTS world file?",
			  path.c_str());
			return;
		}
		for (MSTSFileNode* node=wf->children; node!=NULL;
		  node=node->next) {
//			fprintf(stderr," %p %p %p\n",
//			  node,node->value,node->next);
			if (node->value==NULL ||
			  (*(node->value)!="TrackObj" &&
			   *(node->value)!="Static" &&
			   *(node->value)!="Transfer" &&
			   *(node->value)!="Forest" &&
			   *(node->value)!="Dyntrack" &&
			   *(node->value)!="Signal" &&
			   *(node->value)!="LevelCr" &&
			   *(node->value)!="Speedpost" &&
			   *(node->value)!="Hazard" &&
			   *(node->value)!="CollideObject" &&
			   *(node->value)!="Gantry")) {
#if 0
				MSTSFileNode* file= node->next ?
				  node->next->children->find("FileName") : NULL;
				if (node->value!=NULL)
					fprintf(stderr,"unhandled %s %s\n",
					  node->value->c_str(),
					  file&&file->getChild(0)->value?
					  file->getChild(0)->value->c_str():"");
#endif
				continue;
			}
			MSTSFileNode* next= node->next;
			MSTSFileNode* file= next->children->find("FileName");
			MSTSFileNode* pos= next->children->find("Position");
			MSTSFileNode* qdir= next->children->find("QDirection");
			if (pos==NULL || qdir==NULL)
				continue;
			long staticFlags= strtol(next->get("StaticFlags")->get(0)->c_str(),NULL,16);
//			flagCount[staticFlags]++;
			// 0x2000 round shadow, 0x4000 rect shadow, 0x8000 tree line shadow, 0x10000 dynamic shadow
			// 0x40000 terrain, 0x80000 animate, 0x200000 global
			vsg::ref_ptr<vsg::Node> model;
			if (*(node->value)=="TrackObj" && file!=NULL) {
				Track::SwVertex* swVertex= NULL;
				if (next->children->find("JNodePosn") != NULL) {
					MSTSFileNode* uid=
					  next->children->find("UiD");
					if (uid != NULL) {
						int swid=
						  atoi(uid->getChild(0)->
						  value->c_str());
						SwVertexMap::iterator i=
						  tile->swVertexMap.find(swid);
						if (i !=
						  tile->swVertexMap.end()) {
							swVertex= i->second;
							//fprintf(stderr,
							//  "swid %p %d %p\n",
							//  tile,swid,swVertex);
						}
					}
				}
				int sectionIdx= atoi(next->get("SectionIdx")->get(0)->c_str());
				model= loadTrackModel(file->getChild(0)->value,
				  swVertex,sectionIdx);
			} else if (*(node->value)=="Dyntrack") {
				model= makeDynTrack(next);
			} else if (*(node->value)=="Transfer") {
				model= makeTransfer(next,
				  file->getChild(0)->value,tile,pos,qdir);
				if (model)
					noShadowModels->addChild(model);
				continue;
			} else if (*(node->value)=="Forest") {
				model= makeForest(next,tile,pos,qdir);
			} else if (*(node->value)=="Hazard" && file!=NULL) {
				model=
				  loadHazardModel(file->getChild(0)->value);
			} else if (*(node->value)=="Signal") {
				MSTSSignal* signal= findSignalInfo(next,tile);
				model=
				  loadStaticModel(file->getChild(0)->value,
				  signal);
#if 0
				if (model && signalSwitchStands)
				  model= attachSwitchStand(tile,model,
				    x0+atof(pos->getChild(0)->value->c_str()),
				    z0+atof(pos->getChild(2)->value->c_str()),
				    atof(pos->getChild(1)->value->c_str()));
#endif
			} else if (*(node->value)=="LevelCr" && file) {
				model=
				  loadStaticModel(file->getChild(0)->value,NULL,true);
			} else if (file != NULL) {
				model=
				  loadStaticModel(file->getChild(0)->value);
			}
			if (!model)
				continue;
#if 0
			if (file && file->getChild(0)->value &&
			  (ignorePolygon.size()>0 || ignoreShapeMap.size()>0) &&
			  ignoreShape(file->getChild(0)->value,
			  x0+atof(pos->getChild(0)->value->c_str()),
			  z0+atof(pos->getChild(2)->value->c_str()),
			  atof(pos->getChild(1)->value->c_str())))
				continue;
#endif
			vsg::dquat q(
			  -atof(qdir->getChild(0)->value->c_str()),
			  -atof(qdir->getChild(1)->value->c_str()),
			  -atof(qdir->getChild(2)->value->c_str()),
			  atof(qdir->getChild(3)->value->c_str()));
			double x= x0+atof(pos->getChild(0)->value->c_str());
			double y= z0+atof(pos->getChild(2)->value->c_str());
			double z= atof(pos->getChild(1)->value->c_str());
			auto mt= vsg::MatrixTransform::create();
			mt->matrix= vsg::dmat4(1,0,0,0, 0,0,1,0, 0,1,0,0, x,y,z,1) * vsg::rotate(q);
			mt->addChild(model);
			if (!shadowAll && (staticFlags&0x1e000)==0) {
//				fprintf(stderr,"no shadow %ld %s %s\n",
//				  staticFlags,node->value->c_str(),file->get(0)->c_str());
				noShadowModels->addChild(mt);
			} else {
				tile->models->addChild(mt);
			}
		}
	} catch (const char* msg) {
		//fprintf(stderr,"loadModels caught %s %s\n",msg,path.c_str());
	} catch (const std::exception& error) {
		//fprintf(stderr,"loadModels caught %s %s\n",
		//  error.what(),path.c_str());
	}
	}
//	std::cerr<<"load models "<<path<<" "<<tile->models->children.size()<<" "<<
//	  noShadowModels->children.size()<<"\n";
//	for (auto i: flagCount)
//		std::cerr<<" "<<std::hex<<i.first<<" "<<std::dec<<i.second<<"\n";
	makeWater(tile,waterLevelDelta-1,"waterbot.ace",0);
	makeWater(tile,waterLevelDelta-.5,"watermid.ace",1);
	makeWater(tile,waterLevelDelta,"watertop.ace",2);
//	fprintf(stderr,"tile models %d\n",tile->models->getNumChildren());
//	cleanStaticModelMap();
//	fprintf(stderr,"cleanStatic\n");
//	cleanACECache();
//	fprintf(stderr,"cleanACE\n");
}

void MSTSRoute::cleanStaticModelMap()
{
	for (auto i=staticModelMap.begin(); i!=staticModelMap.end(); i++) {
		if (i->second->model==NULL || i->second->animation)
			continue;
		if (i->second->model->referenceCount() <= 1) {
//			fprintf(stderr,"unused %s %d\n",
//			  i->first.c_str(),i->second->referenceCount());
			i->second->model->unref();
			i->second->model= NULL;
//		} else {
//			fprintf(stderr,"ref count %s %d\n",
//			  i->first.c_str(),i->second->referenceCount());
		}
	}
}

//	reads a binary world file
int MSTSRoute::readBinWFile(const char* wfilename, Tile* tile,
  float x0, float z0)
{
	MSTSBFile reader;
	if (reader.open(wfilename))
		return 0;
//	fprintf(stderr,"%s is binary %d\n",wfilename,reader.compressed);
	Byte buf[16];
	reader.getBytes(buf,16);
	int prevCode= 0;
	int remainingBytes= 0;
	float posX,posY,posZ,qDirX,qDirY,qDirZ,qDirW;
	string filename;
	int uid= 0;
	int sectionIdx= 0;
	bool print= false;
	bool visible= false;
	TrackSections trackSections;
	float width= 0;
	float height= 0;
	for (;;) {
		int code= reader.getShort();
		int flags= reader.getShort();
		int len= reader.getInt();
		if (code == 0)
			break;
		//fprintf(stderr,"%d %d\n",code,len);
		switch (code) {
		 case 75: // world_file
			reader.getString();
			break;
		 case 6: // dyntrack
		 case 3: // static
		 case 56: // gantry?
		 case 63: // transfer
			prevCode= code;
			remainingBytes= 2*len+8 -1 - reader.getString().size();
			filename= "";
			//fprintf(stderr,"static %d %d %x %d\n",code,len,flags,
			//  remainingBytes);
			//reader.getBytes(NULL,len);
			break;
		 case 5: // trackobj
			prevCode= code;
			remainingBytes= 2*len+8 -1 - reader.getString().size();
			filename= "";
			//fprintf(stderr,"trackobj %d %d %x %d\n",
			//code,len,flags,remainingBytes);
			//reader.getBytes(NULL,len);
			break;
		 case 8: // forest
//			fprintf(stderr,"forest %d %d %x\n",code,len,flags);
			reader.getBytes(NULL,len);
			remainingBytes= len+8;
			break;
		 case 11: // collide
			//fprintf(stderr,"collide %d %d %x\n",code,len,flags);
			reader.getBytes(NULL,len);
			remainingBytes= len+8;
			break;
		 case 17: // signal
			prevCode= code;
			remainingBytes= 2*len+8 -1 - reader.getString().size();
			//fprintf(stderr,"signal %d %d %x\n",code,len,flags);
			//reader.getBytes(NULL,len);
			break;
		 case 60: // platform
			//fprintf(stderr,"platform %d %d %x\n",code,len,flags);
			reader.getBytes(NULL,len);
			remainingBytes= len+8;
			break;
		 case 61: // siding?
			//fprintf(stderr,"platform %d %d %x\n",code,len,flags);
			reader.getBytes(NULL,len);
			remainingBytes= len+8;
			break;
		 case 62: // levelcr
			prevCode= code;
			remainingBytes= 2*len+8 -1 - reader.getString().size();
			//print= true;
			//fprintf(stderr,"levelcr %d %d %x\n",code,len,flags);
			//reader.getBytes(NULL,len);
			break;
		 case 64: // speedpost
			prevCode= code;
			remainingBytes= 2*len+8 -1 - reader.getString().size();
			//fprintf(stderr,"speedpost %d %d %x\n",code,len,flags);
			//reader.getBytes(NULL,len);
			break;
		 case 65: // hazard
			//fprintf(stderr,"hazard %d %d %x\n",code,len,flags);
			reader.getBytes(NULL,len);
			remainingBytes= len+8;
			break;
		 case 76: // watermark
			//fprintf(stderr,"watermark %d %d %x\n",code,len,flags);
			remainingBytes= len+8;
			reader.getBytes(NULL,len);
			break;
		 case 95: // filename
			reader.getString();
			{
				int n= reader.getShort();
				filename= reader.getString(n);
				if (print)
					fprintf(stderr,"  filename %d %ld %s\n",
					  n,filename.size(),
					  filename.c_str());
			}
			break;
		 case 97: // position
			reader.getString();
			posX= reader.getFloat();
			posY= reader.getFloat();
			posZ= reader.getFloat();
			if (print)
				fprintf(stderr,"  position %f %f %f\n",
				  posX,posY,posZ);
			break;
		 case 645: // qdirection
			reader.getString();
			qDirX= reader.getFloat();
			qDirY= reader.getFloat();
			qDirZ= reader.getFloat();
			qDirW= reader.getFloat();
			if (print)
				fprintf(stderr,"  qdir %f %f %f %f\n",
				  qDirX,qDirY,qDirZ,qDirW);
			break;
		 case 279: // viewdbsphere
		 case 284: // vdbidcount
		 case 280: // radius
		 case 283: // vdbid
			reader.getBytes(NULL,len);
			break;
		 case 101: // static detaillevel
		 case 104: // static flags
		 case 105: // collide flags
			//reader.getString();
			//reader.getInt();
			//fprintf(stderr," %d %x\n",code,reader.getInt());
			reader.getBytes(NULL,len);
			break;
		 case 193: // elevation
			//reader.getString();
			//reader.getFloat();
			//fprintf(stderr," %d %f\n",code,reader.getFloat());
			reader.getBytes(NULL,len);
			break;
		 case 119: // sectionidx
			reader.getString();
			sectionIdx= reader.getInt();
			break;
		 case 108: // uid
			reader.getString();
			uid= reader.getInt();
			break;
		 case 109: // tracksections
			reader.getString();
			trackSections.clear();
			remainingBytes+= len-1;
			break;
		 case 110: // tracksection
			if (print)
				fprintf(stderr,"tracksection %d %d %x\n",
				  code,len,flags);
			if (len == 26) {
				reader.getString();
				reader.getShort();//section curve code
				reader.getShort();//section curve flags
				reader.getInt();//section curve length
				reader.getString();
				int flag= reader.getInt();//section curve flag
				int id= reader.getInt();//section id
				float d= reader.getFloat();
				float r= reader.getFloat();
				if (d!=0 || r!=0)
					trackSections.push_back(
					  TrackSection(d,r));
				if (print)
				fprintf(stderr," %f %f %d %d %x\n",d,r,
				  (int)trackSections.size(),id,flag);
			} else {
				reader.getBytes(NULL,len);
			}
			break;
		 case 852: // width
			if (len == 5) {
				reader.getString();
				width= reader.getFloat();
			} else {
				reader.getBytes(NULL,len);
			}
			break;
		 case 853: // height
			if (len == 5) {
				reader.getString();
				height= reader.getFloat();
			} else {
				reader.getBytes(NULL,len);
			}
			break;
		 case 823:  // levelCrData
			reader.getString();
			visible= ((reader.getInt()&0x1) == 0);
			reader.getInt();
			//fprintf(stderr," %d %x %x\n",code,reader.getInt(),
			//  reader.getInt());
			break;
		 default:
//			if (print || remainingBytes<0)
//				fprintf(stderr,"unknown %d %d %x\n",
//				  code,len,flags);
			reader.getBytes(NULL,len);
			break;
		}
		remainingBytes-= len+8;
		if (print)
			fprintf(stderr," %d remaining %d %d %x\n",
			  remainingBytes,code,len,flags);
		if (remainingBytes == 0) {
			if (print)
				fprintf(stderr,"prev %d\n",prevCode);
			print= false;
			vsg::ref_ptr<vsg::Node> model;
			switch (prevCode) {
			  case 62: // levelcr
				//fprintf(stderr,"levelcr %d\n",visible);
				if (visible)
					model= loadStaticModel(&filename,NULL,true);
				break;
			  case 17: // signal
				model= loadStaticModel(&filename);
				break;
			  case 3: // static
			  case 56: // gantry
			  case 64: // speedpost
				model= loadStaticModel(&filename);
//				if (prevCode==3 && model)
//					model->setNodeMask(1);
//				if (prevCode==17 && model)
//					model= attachSwitchStand(tile,model,
//					  x0+posX,z0+posZ,posY);
				break;
			  case 5: // trackobj
				{
					Track::SwVertex* swVertex= NULL;
					SwVertexMap::iterator i=
					  tile->swVertexMap.find(uid);
					if (i != tile->swVertexMap.end())
						swVertex= i->second;
					model= loadTrackModel(&filename,
					  swVertex,sectionIdx);
				}
				break;
			  case 6: // trackobj
				model= makeDynTrack(trackSections,false);
				break;
			  case 63: // transfer
				model= makeTransfer(&filename,tile,
				  vsg::vec3(posX,posY,posZ),
				  vsg::quat(-qDirX,-qDirY,-qDirZ,qDirW),
				  width,height);
				tile->models->addChild(model);
				model= NULL;
				break;
			  default:
				break;
			}
			if (model != NULL) {
				vsg::dquat q(-qDirX,-qDirY,-qDirZ,qDirW);
				double x= x0+posX;
				double y= z0+posZ;
				double z= posY;
				vsg::ref_ptr<vsg::MatrixTransform> mt=
				  vsg::MatrixTransform::create();
				mt->matrix= vsg::dmat4(1,0,0,0, 0,0,1,0, 0,1,0,0, x,y,z,1) * vsg::rotate(q);
				mt->addChild(model);
				tile->models->addChild(mt);
			}
			remainingBytes= -1;
			visible= false;
			prevCode= 0;
		}
	}
	return 1;
}

//	loads a static model
//	just returns a pointer if already loaded
vsg::ref_ptr<vsg::Node> MSTSRoute::loadStaticModel(string* filename,
  MSTSSignal* signal, bool isLevelCr)
{
	if (filename == NULL)
		return {};
	int idx= filename->rfind("\\");
	if (idx != string::npos) {
		filename->erase(0,idx+1);
//		fprintf(stderr,"remove path %s\n",filename->c_str());
	}
	if (signal && strncasecmp(filename->c_str(),"hsuq",4)==0)
		signal->lightOffset= vsg::vec3(.23,-.23,-.08);
	else if (signal)
		signal->lightOffset= vsg::vec3(0,0,-.12);
	auto i= staticModelMap.find(*filename);
	if (i!=staticModelMap.end() && i->second->model) {
		if (!signal)
			return i->second->model;
		auto animation= TwoStateAnimation::create();
		auto clone= i->second->cloneModel(animation,signal);
		signal->animation= animation;
		signal->model= clone;
		signal->createLights(vsgOptions);
		return clone;
	}
	string path= rShapesDir+dirSep+*filename;
//	fprintf(stderr,"loading static model %s\n",path.c_str());
	MSTSShape shape;
	shape.vsgOptions= vsgOptions;
	shape.signal= signal;
#if 0
	int tid,pi,pj;
	if (sscanf(filename->c_str(),"t-%x_%d_%d.s",&tid,&pi,&pj) == 3) {
		string tname= filename->substr(1,9);
		int pindex= pi*16+pj;
		TerrainTileMap::iterator i= terrainTileMap.find(tname);
		if (i != terrainTileMap.end()) {
			Tile* tile= i->second;
			Patch* patch= &tile->patches[pindex];
			osg::StateSet* ss=
			  tile->terrModel->getChild(pindex)->getStateSet();
			shape.mtStateSet= ss;
			shape.mtUVMult= tile->microTexUVMult;
			shape.patchU0= .5;//patch->u0 - patch->dudx*8;
			shape.patchV0= .5;//patch->v0 + patch->dvdz*8;
			shape.patchDuDx= patch->dudx*16/128;
			shape.patchDvDz= -patch->dvdz*16/128;
		}
	}
#endif
	try {
		shape.readFile(path.c_str(),rTexturesDir.c_str());
	} catch (const char* msg) {
		try {
			path= gShapesDir+dirSep+*filename;
			shape.readFile(path.c_str(),rTexturesDir.c_str(),
			  gTexturesDir.c_str());
		} catch (const char* msg) {
			fprintf(stderr,"loadStaticModel caught %s for %s\n",
			  msg,filename->c_str());
			return {};
		}
	}
	try {
		shape.fixTop();
		auto model= shape.createModel(0);
		if (!model) {
			fprintf(stderr,"failed to load static model %s\n",
			  path.c_str());
			return {};
		}
		auto animation= shape.animation;
		auto animated= shape.getAnimatedTransforms();
		AnimModelInfo* ami= new AnimModelInfo(model,animation,animated);
		if (signal)
			ami->addSignal(signal);
		staticModelMap[*filename]= ami;
		if (signal) {
			animation= TwoStateAnimation::create();
			auto clone= ami->cloneModel(animation,signal);
			signal->animation= animation;
			signal->model= clone;
			signal->createLights(vsgOptions);
			return clone;
		}
		if (isLevelCr && animation) {
			for (auto s: animation->samplers)
				s->update(s->maxTime());
		}
		return model;
	} catch (const char* msg) {
		fprintf(stderr,"loadStaticModel caught %s for %s\n",
		  msg,filename->c_str());
		return {};
	} catch (const std::exception& error) {
		fprintf(stderr,"loadStaticModel caught %s for %s\n",
		  error.what(),filename->c_str());
		return {};
	}
}

//	loads a track model and attaches it to the Track data so it
//	can be animated
vsg::ref_ptr<vsg::Node> MSTSRoute::loadTrackModel(string* filename,
  Track::SwVertex* swVertex, int shapeIdx)
{
	if (filename == NULL)
		return {};
	if (swVertex && swVertex->model)
		return swVertex->model;
	int idx= filename->rfind("\\");
	if (idx != string::npos) {
		filename->erase(0,idx+1);
//		fprintf(stderr,"remove tm path %s\n",filename->c_str());
	}
	auto i= trackModelMap.find(*filename);
	if (i != trackModelMap.end() && i->second->model) {
		if (!i->second->animation) {
			if (swVertex)
				swVertex->model= i->second->model;
			return i->second->model;
		}
		auto animation= TwoStateAnimation::create();
		auto clone= i->second->cloneModel(animation);
		if (swVertex) {
			swVertex->model= clone;
			swVertex->animation= animation;
			animation->max1= true;
			animation->time= swVertex->isReversed() ? 0 : 1;
		}
		return clone;
	}
	string path= idx != string::npos ?
	  rShapesDir+dirSep+*filename : gShapesDir+dirSep+*filename;
//	fprintf(stderr,"loading track model %s %p\n",path.c_str(),swVertex);
	MSTSShape shape;
	shape.vsgOptions= vsgOptions;
	try {
		shape.readFile(path.c_str(),rTexturesDir.c_str(),
		  gTexturesDir.c_str());
		shape.fixTop();
		auto model= shape.createModel(0,10,false,true);
		auto animation= shape.animation;
		auto animated= shape.getAnimatedTransforms();
		if (wireHeight > 0) {
			auto wire= makeWireModel(shapeIdx);
			if (wire) {
				auto g= vsg::Group::create();
				g->addChild(wire);
				g->addChild(model);
				model= g;
			}
		}
		AnimModelInfo* ami= new AnimModelInfo(model,animation,animated);
		trackModelMap[*filename]= ami;
		if (swVertex) {
			auto animation= TwoStateAnimation::create();
			auto clone= ami->cloneModel(animation);
			swVertex->model= clone;
			swVertex->animation= animation;
			animation->max1= true;
			animation->time= swVertex->isReversed() ? 0 : 1;
			return clone;
		}
		return model;
	} catch (const char* msg) {
		fprintf(stderr,"loadTrackModel caught %s\n",msg);
		return {};
	} catch (const std::exception& error) {
		fprintf(stderr,"loadTrackModel caught %s\n",error.what());
		return {};
	}
}

vsg::ref_ptr<vsg::Node> MSTSRoute::makeWireModel(int shapeIdx)
{
	if (dynTrackBase == NULL && srDynTrack)
		makeSRDynTrackShapes();
	if (dynTrackBase == NULL && ustDynTrack)
		makeUSTDynTrackShapes();
	if (dynTrackBase==NULL && makeDynTrackShapes())
		;
	else if (dynTrackBase==NULL && makeUSTDynTrackShapes())
		;
	if (!dynTrackWire)
		return {};
	auto i= tSection.shapeMap.find(shapeIdx);
	if (i == tSection.shapeMap.end())
		return {};
	Track track;
	for (int j=0; j<i->second->paths.size(); j++) {
		auto path= i->second->paths[j];
		float x= path->start[2];
		float y= path->start[0];
		float radians= path->angle*M_PI/180;
		float dx= cos(radians);
		float dy= sin(radians);
		Track::Vertex* pv= track.addVertex(Track::VT_SIMPLE,y,x,0);
		for (int n=0; n<path->sections.size(); n++) {
			auto k= tSection.curveMap.find(path->sections[n]);
			if (k == tSection.curveMap.end()) {
				float d= tSection.lengthMap[path->sections[n]];
				x+= dx*d;
				y+= dy*d;
			} else {
				float d= k->second->angle*M_PI/180;
				float r= k->second->radius;
				float x0= 1;
				float y0= 0;
				float cs= .9998477;
				float sn= -.0174524;
				float sr= d>0 ? r : -r;
				int m= (int)(abs(d/sn));
				for (int i=0; i<m-1; i++) {
					float x1= cs*x0 + sn*y0;
					float y1= cs*y0 - sn*x0;
					float cy= sr*(1-x1);
					float cx= r*y1;
					float vx= x + dx*cx - dy*cy;
					float vy= y + dy*cx + dx*cy;
					Track::Vertex* v= track.addVertex(Track::VT_SIMPLE,vy,vx,0);
					track.addEdge(Track::ET_STRAIGHT,pv,n==0?0:1,v,0);
					x0= x1;
					y0= y1;
					pv= v;
				}
				float a= atan2(dy,dx);
				x0= sr*sin(d);
				y0= sr*(1-cos(d));
				x+= dx*x0 - dy*y0;
				y+= dy*x0 + dx*y0;
				dx= cos(a+d);
				dy= sin(a+d);
			}
			Track::Vertex* v= track.addVertex(Track::VT_SIMPLE,y,x,0);
			track.addEdge(Track::ET_STRAIGHT,pv,n==0?0:1,v,0);
			pv= v;
		}
	}
	auto group= vsg::Group::create();
	track.shape= dynTrackWire;
	auto geom= track.makeGeometry(vsgOptions);
	if (!geom)
		return {};
	group->addChild(geom);
	vsg::ref_ptr<vsg::MatrixTransform> mt= vsg::MatrixTransform::create();
	mt->matrix= vsg::dmat4(1,0,0,0, 0,0,1,0, 0,1,0,0, 0,0,0,1);
	mt->addChild(group);
	return mt;
}

vsg::ref_ptr<vsg::Node> MSTSRoute::loadHazardModel(string* filename)
{
	if (filename == NULL)
		return {};
//	fprintf(stderr,"hazard %s\n",filename->c_str());
	string path= routeDir+dirSep+*filename;
	MSTSFile file;
	file.readFile(path.c_str());
	MSTSFileNode* wf= file.find("Tr_Worldfile");
	if (wf == NULL) {
		fprintf(stderr,"%s not a MSTS hazard file?",
		  path.c_str());
		return {};
	}
	MSTSFileNode* fileNm= wf->children->find("FileName");
	if (fileNm == NULL)
		return {};
//	fprintf(stderr,"load hazard %s\n",fileNm->getChild(0)->value->c_str());
	auto model= loadStaticModel(fileNm->getChild(0)->value);
//	fprintf(stderr,"load hazard %p\n",model);
	return model;
}

//	makes 3D models for dynamic track
vsg::ref_ptr<vsg::Node> MSTSRoute::makeDynTrack(MSTSFileNode* dynTrack)
{
	MSTSFileNode* sections= dynTrack->children->find("TrackSections");
	if (sections == NULL)
		return NULL;
	bool bridge= false;
	MSTSFileNode* staticFlags= dynTrack->children->find("StaticFlags");
	if (staticFlags != NULL) {
		MSTSFileNode* p= staticFlags->getChild(0);
		if (p && p->value &&
		  strtol(p->value->c_str(),NULL,16)>0x10000000)
			bridge= true;
//		fprintf(stderr,"bridge %d\n",bridge);
	}
	TrackSections trackSections;
	for (MSTSFileNode* node=sections->children; node!=NULL;
	  node=node->next) {
		if (node->value == NULL)
			continue;
		MSTSFileNode* p= node->next->getChild(2);
		if (p==NULL || p->value==NULL)
			continue;
		int id= atoi(p->value->c_str());
		if (id < 0)
			continue;
		p= node->next->getChild(3);
		if (p==NULL || p->value==NULL)
			continue;
		float d= atof(p->value->c_str());
		if (d == 0)
			continue;
		p= node->next->getChild(4);
		if (p==NULL || p->value==NULL)
			continue;
		float r= atof(p->value->c_str());
		trackSections.push_back(TrackSection(d,r));
	}
	return makeDynTrack(trackSections,bridge);
}

vsg::ref_ptr<vsg::Node> MSTSRoute::makeDynTrack(TrackSections& trackSections, bool bridge)
{
	if (dynTrackBase == NULL && srDynTrack)
		makeSRDynTrackShapes();
	if (dynTrackBase == NULL && ustDynTrack)
		makeUSTDynTrackShapes();
	if (dynTrackBase==NULL && makeDynTrackShapes())
		;
	else if (dynTrackBase==NULL && makeUSTDynTrackShapes())
		;
	Track track;
	Track::Vertex* pv= track.addVertex(Track::VT_SIMPLE,0,0,0);
	float x= 0;
	float y= 0;
	float dx= 1;
	float dy= 0;
	for (int n=0; n<trackSections.size(); n++) {
		float d= trackSections[n].dist;
		float r= trackSections[n].radius;
		if (r == 0) {
			x+= dx*d;
			y+= dy*d;
		} else {
			float x0= dx;
			float y0= dy;
			float cs= .9998477;
			float sn= -.0174524;
			//float sn= d>0 ? .0174524 : -.0174524;
			float sr= d>0 ? r : -r;
			int m= (int)(abs(d/sn));
			for (int i=0; i<m; i++) {
				float x1= cs*x0 + sn*y0;
				float y1= cs*y0 - sn*x0;
				Track::Vertex* v=
				  track.addVertex(Track::VT_SIMPLE,
				  y+sr*(1-x1),x+r*y1,0);
				track.addEdge(Track::ET_STRAIGHT,pv,
				  n==0?0:1,v,0);
				x0= x1;
				y0= y1;
				pv= v;
			}
			if (d < 0) {
				x+= r*sin(-d);
				y-= r*(1-cos(d));
			} else {
				x+= r*sin(d);
				y+= r*(1-cos(d));
			}
			cs= cos(-d);
			sn= sin(-d);
			x0= cs*dx + sn*dy;
			y0= cs*dy - sn*dx;
			dx= x0;
			dy= y0;
		}
		Track::Vertex* v= track.addVertex(Track::VT_SIMPLE,y,x,0);
		track.addEdge(Track::ET_STRAIGHT,pv,n==0?0:1,v,0);
		pv= v;
	}
	auto group= vsg::Group::create();
	track.shape= dynTrackRails;
	group->addChild(track.makeGeometry(vsgOptions));
	if (!bridge) {
		track.shape= dynTrackBase;
		group->addChild(track.makeGeometry(vsgOptions,true));
		if (bermHeight > 0) {
			track.shape= dynTrackBerm;
			group->addChild(track.makeGeometry(vsgOptions));
		}
	} else if (bridgeBase) {
		track.shape= dynTrackBridge;
		group->addChild(track.makeGeometry(vsgOptions));
	}
	if (!bridge && dynTrackTies) {
		track.shape= dynTrackTies;
		group->addChild(track.makeGeometry(vsgOptions,true));
	}
	if (wireHeight>0 && dynTrackWire) {
		track.shape= dynTrackWire;
		group->addChild(track.makeGeometry(vsgOptions));
	}
	vsg::ref_ptr<vsg::MatrixTransform> mt= vsg::MatrixTransform::create();
	mt->matrix= vsg::dmat4(1,0,0,0, 0,0,1,0, 0,1,0,0, 0,0,0,1);
	mt->addChild(group);
	return mt;
}

//	makes profile information for dynamic track
bool MSTSRoute::makeDynTrackShapes()
{
	string path= rTexturesDir+dirSep+"acleantrack1.ace";
	vsg::ref_ptr<vsg::Data> image= readCacheACEFile(path.c_str());
	if (!image) {
		path= gTexturesDir+dirSep+"acleantrack1.ace";
		image= readCacheACEFile(path.c_str());
	}
	if (!image)
		return false;
	dynTrackBase= new TrackShape;
	dynTrackBase->image= image;
//	OR uses -.153916 .862105
//	default MSTS track uses -.139 .862 and .2 per meter
	dynTrackBase->offsets.push_back(TrackShape::Offset(-2.5,-.18));
	dynTrackBase->offsets.push_back(TrackShape::Offset(-1.5,-.2));
	dynTrackBase->offsets.push_back(TrackShape::Offset(1.5,-.2));
	dynTrackBase->offsets.push_back(TrackShape::Offset(2.5,-.18));
	dynTrackBase->surfaces.push_back(
	  TrackShape::Surface(0,1,-.139,.062,5,4));
	dynTrackBase->surfaces.push_back(
	  TrackShape::Surface(1,2,.062,.662,5,4));
	dynTrackBase->surfaces.push_back(
	  TrackShape::Surface(2,3,.662,.862,5,4));
	dynTrackBase->matchOffsets();
	path= rTexturesDir+dirSep+"acleantrack2.ace";
	image= readCacheACEFile(path.c_str());
	if (!image) {
		path= gTexturesDir+dirSep+"acleantrack2.ace";
		image= readCacheACEFile(path.c_str());
	}
	dynTrackBridge= new TrackShape;
	dynTrackBridge->image= image;
	dynTrackBridge->offsets.push_back(TrackShape::Offset(-1.5,0));
	dynTrackBridge->offsets.push_back(TrackShape::Offset(-1.5,-.2));
	dynTrackBridge->offsets.push_back(TrackShape::Offset(1.5,-.2));
	dynTrackBridge->offsets.push_back(TrackShape::Offset(1.5,0));
	dynTrackBridge->offsets.push_back(TrackShape::Offset(-1,.4));
	dynTrackBridge->offsets.push_back(TrackShape::Offset(-1,0));
	dynTrackBridge->offsets.push_back(TrackShape::Offset(1,0));
	dynTrackBridge->offsets.push_back(TrackShape::Offset(1,.4));
	if (bermHeight > 0) {
		dynTrackBridge->offsets.push_back(
		  TrackShape::Offset(-1.1-.2*bermHeight,.4+bermHeight));
		dynTrackBridge->offsets.push_back(TrackShape::Offset(-1.1,.4));
		dynTrackBridge->offsets.push_back(TrackShape::Offset(1.1,.4));
		dynTrackBridge->offsets.push_back(
		  TrackShape::Offset(1.1+.2*bermHeight,.4+bermHeight));
	}
	dynTrackBridge->surfaces.push_back(
	  TrackShape::Surface(0,1,-.139,.062,5,4));
	dynTrackBridge->surfaces.push_back(
	  TrackShape::Surface(1,2,.062,.662,5,4));
	dynTrackBridge->surfaces.push_back(
	  TrackShape::Surface(2,3,.662,.862,5,4));
	dynTrackBridge->surfaces.push_back(
	  TrackShape::Surface(3,0,.062,.662,5,4));
	dynTrackBridge->surfaces.push_back(
	  TrackShape::Surface(4,5,-.139,.062,5,4));
	dynTrackBridge->surfaces.push_back(
	  TrackShape::Surface(6,7,.662,.862,5,4));
	if (bermHeight > 0) {
		dynTrackBridge->surfaces.push_back(
		  TrackShape::Surface(8,9,-.139,.062,5,4));
		dynTrackBridge->surfaces.push_back(
		  TrackShape::Surface(10,11,.662,.862,5,4));
	}
	dynTrackBridge->matchOffsets();
	dynTrackRails= new TrackShape;
	dynTrackRails->image= image;
	dynTrackRails->offsets.push_back(TrackShape::Offset(.718,-.325));
	dynTrackRails->offsets.push_back(TrackShape::Offset(.868,-.325));
	dynTrackRails->offsets.push_back(TrackShape::Offset(.718,-.2));
	dynTrackRails->offsets.push_back(TrackShape::Offset(.868,-.2));
	dynTrackRails->offsets.push_back(TrackShape::Offset(-.718,-.325));
	dynTrackRails->offsets.push_back(TrackShape::Offset(-.868,-.325));
	dynTrackRails->offsets.push_back(TrackShape::Offset(-.718,-.2));
	dynTrackRails->offsets.push_back(TrackShape::Offset(-.868,-.2));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(0,1,.12,.22,-4,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(2,0,.01,.11,-4,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(1,3,.11,.01,-4,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(5,4,.12,.22,-4,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(4,6,.01,.11,-4,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(7,5,.11,.01,-4,4));
	dynTrackRails->matchOffsets();
	if (bermHeight > 0) {
		string path= rTexturesDir+dirSep+"acleantrackbase.ace";
		image= readCacheACEFile(path.c_str());
		dynTrackBerm= new TrackShape;
		dynTrackBerm->image= image;
		dynTrackBerm->offsets.push_back(TrackShape::Offset(
		  -2.75-1.5*bermHeight,bermHeight));
		dynTrackBerm->offsets.push_back(TrackShape::Offset(-2.75,.1));
		dynTrackBerm->offsets.push_back(TrackShape::Offset(2.75,.1));
		dynTrackBerm->offsets.push_back(TrackShape::Offset(
		  2.75+1.5*bermHeight,bermHeight));
		dynTrackBerm->surfaces.push_back(
		  TrackShape::Surface(0,1,0,.4,50,4));
		dynTrackBerm->surfaces.push_back(
		  TrackShape::Surface(1,2,.4,.6,50,4));
		dynTrackBerm->surfaces.push_back(
		  TrackShape::Surface(2,3,.6,1,50,4));
		dynTrackBerm->matchOffsets();
		dynTrackBerm->endVerts.push_back(TrackShape::EndVert(0,0,.1));
		dynTrackBerm->endVerts.push_back(TrackShape::EndVert(3,1,.1));
		dynTrackBerm->endVerts.push_back(TrackShape::EndVert(2,.6,.2));
		dynTrackBerm->endVerts.push_back(TrackShape::EndVert(1,.4,.2));
	}
	if (wireHeight <= 0)
		return true;
	dynTrackWire= new TrackShape;
	float r= .015;
	dynTrackWire->offsets.push_back(TrackShape::Offset(0,-wireHeight));
	dynTrackWire->offsets.push_back(TrackShape::Offset(r,-wireHeight-r));
	dynTrackWire->offsets.push_back(TrackShape::Offset(0,-wireHeight-2*r));
	dynTrackWire->offsets.push_back(TrackShape::Offset(-r,-wireHeight-r));
	dynTrackWire->surfaces.push_back(TrackShape::Surface(0,1,0,0,0,0));
	dynTrackWire->surfaces.push_back(TrackShape::Surface(1,2,0,0,0,0));
	dynTrackWire->surfaces.push_back(TrackShape::Surface(2,3,0,0,0,0));
	dynTrackWire->surfaces.push_back(TrackShape::Surface(3,0,0,0,0,0));
	dynTrackWire->color= vsg::vec4(.2,.3,.2,1);
	return true;
}

//	makes profile information for scalerail dynamic track
bool MSTSRoute::makeSRDynTrackShapes()
{
	string path= rTexturesDir+dirSep+"sr_track_w1a.ace";
	vsg::ref_ptr<vsg::Data> image= readCacheACEFile(path.c_str());
	if (!image) {
		path= gTexturesDir+dirSep+"sr_track_w1a.ace";
		image= readCacheACEFile(path.c_str());
	}
	if (!image)
		return false;
	dynTrackBase= new TrackShape;
	dynTrackBase->image= image;
//	OR uses -.153916 .862105
//	default MSTS track uses -.139 .862 and .2 per meter
	dynTrackBase->offsets.push_back(TrackShape::Offset(-2.4384,.2));
	dynTrackBase->offsets.push_back(TrackShape::Offset(-1.4478,-.16));
	dynTrackBase->offsets.push_back(TrackShape::Offset(1.4478,-.16));
	dynTrackBase->offsets.push_back(TrackShape::Offset(2.4384,.2));
	dynTrackBase->surfaces.push_back(
	  TrackShape::Surface(0,1,0.,.203,5,4));
	dynTrackBase->surfaces.push_back(
	  TrackShape::Surface(1,2,.203,.797,5,4));
	dynTrackBase->surfaces.push_back(
	  TrackShape::Surface(2,3,.797,1.,5,4));
	dynTrackBase->matchOffsets();
	path= rTexturesDir+dirSep+"sr_track_w3a.ace";
	image= readCacheACEFile(path.c_str());
	if (!image) {
		path= gTexturesDir+dirSep+"sr_track_w3a.ace";
		image= readCacheACEFile(path.c_str());
	}
	dynTrackBridge= new TrackShape;
	dynTrackBridge->image= image;
	dynTrackBridge->offsets.push_back(TrackShape::Offset(-1.5,0));
	dynTrackBridge->offsets.push_back(TrackShape::Offset(-1.5,-.2));
	dynTrackBridge->offsets.push_back(TrackShape::Offset(1.5,-.2));
	dynTrackBridge->offsets.push_back(TrackShape::Offset(1.5,0));
	dynTrackBridge->offsets.push_back(TrackShape::Offset(-1,.4));
	dynTrackBridge->offsets.push_back(TrackShape::Offset(-1,0));
	dynTrackBridge->offsets.push_back(TrackShape::Offset(1,0));
	dynTrackBridge->offsets.push_back(TrackShape::Offset(1,.4));
	if (bermHeight > 0) {
		dynTrackBridge->offsets.push_back(
		  TrackShape::Offset(-1.1-.2*bermHeight,.4+bermHeight));
		dynTrackBridge->offsets.push_back(TrackShape::Offset(-1.1,.4));
		dynTrackBridge->offsets.push_back(TrackShape::Offset(1.1,.4));
		dynTrackBridge->offsets.push_back(
		  TrackShape::Offset(1.1+.2*bermHeight,.4+bermHeight));
	}
	dynTrackBridge->surfaces.push_back(
	  TrackShape::Surface(0,1,-.139,.062,5,4));
	dynTrackBridge->surfaces.push_back(
	  TrackShape::Surface(1,2,.062,.662,5,4));
	dynTrackBridge->surfaces.push_back(
	  TrackShape::Surface(2,3,.662,.862,5,4));
	dynTrackBridge->surfaces.push_back(
	  TrackShape::Surface(3,0,.062,.662,5,4));
	dynTrackBridge->surfaces.push_back(
	  TrackShape::Surface(4,5,-.139,.062,5,4));
	dynTrackBridge->surfaces.push_back(
	  TrackShape::Surface(6,7,.662,.862,5,4));
	if (bermHeight > 0) {
		dynTrackBridge->surfaces.push_back(
		  TrackShape::Surface(8,9,-.139,.062,5,4));
		dynTrackBridge->surfaces.push_back(
		  TrackShape::Surface(10,11,.662,.862,5,4));
	}
	dynTrackBridge->matchOffsets();
	dynTrackRails= new TrackShape;
	dynTrackRails->image= image;
	dynTrackRails->offsets.push_back(TrackShape::Offset(.7175,-.325));
	dynTrackRails->offsets.push_back(TrackShape::Offset(.7826,-.325));
	dynTrackRails->offsets.push_back(TrackShape::Offset(.7175,-.1822));
	dynTrackRails->offsets.push_back(TrackShape::Offset(.7826,-.1822));
	dynTrackRails->offsets.push_back(TrackShape::Offset(-.7175,-.325));
	dynTrackRails->offsets.push_back(TrackShape::Offset(-.7826,-.325));
	dynTrackRails->offsets.push_back(TrackShape::Offset(-.7175,-.1822));
	dynTrackRails->offsets.push_back(TrackShape::Offset(-.7826,-.1822));
	dynTrackRails->offsets.push_back(TrackShape::Offset(.7501,-.330));
	dynTrackRails->offsets.push_back(TrackShape::Offset(-.7501,-.330));
	dynTrackRails->offsets.push_back(TrackShape::Offset(.6850,-.1822));
	dynTrackRails->offsets.push_back(TrackShape::Offset(.7387,-.2000));
	dynTrackRails->offsets.push_back(TrackShape::Offset(.7614,-.2000));
	dynTrackRails->offsets.push_back(TrackShape::Offset(.8152,-.1822));
	dynTrackRails->offsets.push_back(TrackShape::Offset(-.6850,-.1822));
	dynTrackRails->offsets.push_back(TrackShape::Offset(-.7387,-.2000));
	dynTrackRails->offsets.push_back(TrackShape::Offset(-.7614,-.2000));
	dynTrackRails->offsets.push_back(TrackShape::Offset(-.8152,-.1822));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(0,8,.43,.50,2,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(8,1,.50,.57,2,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(2,0,.97,.57,2,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(1,3,.43,.03,2,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(5,9,.57,.50,2,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(9,4,.50,.43,2,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(4,6,.57,.97,2,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(7,5,.03,.43,2,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(10,11,1.,.8,2,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(12,13,.2,.0,2,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(15,14,1.,.8,2,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(17,16,.2,.0,2,4));
	dynTrackRails->matchOffsets();
	if (bermHeight > 0) {
		string path= rTexturesDir+dirSep+"acleantrackbase.ace";
		image= readCacheACEFile(path.c_str());
		dynTrackBerm= new TrackShape;
		dynTrackBerm->image= image;
		dynTrackBerm->offsets.push_back(TrackShape::Offset(
		  -2.75-1.5*bermHeight,bermHeight));
		dynTrackBerm->offsets.push_back(TrackShape::Offset(-2.75,.1));
		dynTrackBerm->offsets.push_back(TrackShape::Offset(2.75,.1));
		dynTrackBerm->offsets.push_back(TrackShape::Offset(
		  2.75+1.5*bermHeight,bermHeight));
		dynTrackBerm->surfaces.push_back(
		  TrackShape::Surface(0,1,0,.4,50,4));
		dynTrackBerm->surfaces.push_back(
		  TrackShape::Surface(1,2,.4,.6,50,4));
		dynTrackBerm->surfaces.push_back(
		  TrackShape::Surface(2,3,.6,1,50,4));
		dynTrackBerm->matchOffsets();
		dynTrackBerm->endVerts.push_back(TrackShape::EndVert(0,0,.1));
		dynTrackBerm->endVerts.push_back(TrackShape::EndVert(3,1,.1));
		dynTrackBerm->endVerts.push_back(TrackShape::EndVert(2,.6,.2));
		dynTrackBerm->endVerts.push_back(TrackShape::EndVert(1,.4,.2));
	}
	if (wireHeight > 0) {
		dynTrackWire= new TrackShape;
		float r= .015;
		dynTrackWire->offsets.push_back(
		  TrackShape::Offset(0,-wireHeight));
		dynTrackWire->offsets.push_back(
		  TrackShape::Offset(r,-wireHeight-r));
		dynTrackWire->offsets.push_back(
		  TrackShape::Offset(0,-wireHeight-2*r));
		dynTrackWire->offsets.push_back(
		  TrackShape::Offset(-r,-wireHeight-r));
		dynTrackWire->surfaces.push_back(
		  TrackShape::Surface(0,1,0,0,0,0));
		dynTrackWire->surfaces.push_back(
		  TrackShape::Surface(1,2,0,0,0,0));
		dynTrackWire->surfaces.push_back(
		  TrackShape::Surface(2,3,0,0,0,0));
		dynTrackWire->surfaces.push_back(
		  TrackShape::Surface(3,0,0,0,0,0));
		dynTrackWire->color= vsg::vec4(.2,.3,.2,1);
	}
	path= rTexturesDir+dirSep+"sr_track_w2a.ace";
	image= readCacheACEFile(path.c_str());
	if (!image) {
		path= gTexturesDir+dirSep+"sr_track_w2a.ace";
		image= readCacheACEFile(path.c_str());
	}
	dynTrackTies= new TrackShape;
	dynTrackTies->image= image;
	dynTrackTies->offsets.push_back(TrackShape::Offset(-1.2954,-.16));
	dynTrackTies->offsets.push_back(TrackShape::Offset(-1.2954,-.1822));
	dynTrackTies->offsets.push_back(TrackShape::Offset(1.2954,-.1822));
	dynTrackTies->offsets.push_back(TrackShape::Offset(2.2954,-.16));
	dynTrackTies->surfaces.push_back(
	  TrackShape::Surface(1,2,.235,.766,5,4));
	dynTrackTies->matchOffsets();
	return true;
}

//	makes profile information for US tracks dynamic track
bool MSTSRoute::makeUSTDynTrackShapes()
{
	string path= rTexturesDir+dirSep+"US_Track3.ace";
	vsg::ref_ptr<vsg::Data> image= readCacheACEFile(path.c_str());
	if (!image) {
		path= gTexturesDir+dirSep+"US_Track3.ace";
		image= readCacheACEFile(path.c_str());
	}
	if (!image) {
		ustDynTrack= false;
		return false;
	}
	dynTrackBase= new TrackShape;
	dynTrackBase->image= image;
	dynTrackBase->offsets.push_back(TrackShape::Offset(-2.6,.2));
	dynTrackBase->offsets.push_back(TrackShape::Offset(-1.7,-.136));
	dynTrackBase->offsets.push_back(TrackShape::Offset(1.7,-.136));
	dynTrackBase->offsets.push_back(TrackShape::Offset(2.6,.2));
	dynTrackBase->surfaces.push_back(
	  TrackShape::Surface(0,1,.862,.7158,5,4));
	dynTrackBase->surfaces.push_back(
	  TrackShape::Surface(1,2,.7158,.0342,5,4));
	dynTrackBase->surfaces.push_back(
	  TrackShape::Surface(2,3,.0342,-.1389,5,4));
	dynTrackBase->matchOffsets();
	path= rTexturesDir+dirSep+"US_Rails3.ace";
	image= readCacheACEFile(path.c_str());
	if (!image) {
		path= gTexturesDir+dirSep+"US_Rails3.ace";
		image= readCacheACEFile(path.c_str());
	}
	dynTrackBridge= new TrackShape;
	dynTrackBridge->image= image;
	dynTrackBridge->offsets.push_back(TrackShape::Offset(-1.5,0));
	dynTrackBridge->offsets.push_back(TrackShape::Offset(-1.5,-.2));
	dynTrackBridge->offsets.push_back(TrackShape::Offset(1.5,-.2));
	dynTrackBridge->offsets.push_back(TrackShape::Offset(1.5,0));
	dynTrackBridge->offsets.push_back(TrackShape::Offset(-1,.4));
	dynTrackBridge->offsets.push_back(TrackShape::Offset(-1,0));
	dynTrackBridge->offsets.push_back(TrackShape::Offset(1,0));
	dynTrackBridge->offsets.push_back(TrackShape::Offset(1,.4));
	if (bermHeight > 0) {
		dynTrackBridge->offsets.push_back(
		  TrackShape::Offset(-1.1-.2*bermHeight,.4+bermHeight));
		dynTrackBridge->offsets.push_back(TrackShape::Offset(-1.1,.4));
		dynTrackBridge->offsets.push_back(TrackShape::Offset(1.1,.4));
		dynTrackBridge->offsets.push_back(
		  TrackShape::Offset(1.1+.2*bermHeight,.4+bermHeight));
	}
	dynTrackBridge->surfaces.push_back(
	  TrackShape::Surface(0,1,-.139,.062,5,4));
	dynTrackBridge->surfaces.push_back(
	  TrackShape::Surface(1,2,.062,.662,5,4));
	dynTrackBridge->surfaces.push_back(
	  TrackShape::Surface(2,3,.662,.862,5,4));
	dynTrackBridge->surfaces.push_back(
	  TrackShape::Surface(3,0,.062,.662,5,4));
	dynTrackBridge->surfaces.push_back(
	  TrackShape::Surface(4,5,-.139,.062,5,4));
	dynTrackBridge->surfaces.push_back(
	  TrackShape::Surface(6,7,.662,.862,5,4));
	if (bermHeight > 0) {
		dynTrackBridge->surfaces.push_back(
		  TrackShape::Surface(8,9,-.139,.062,5,4));
		dynTrackBridge->surfaces.push_back(
		  TrackShape::Surface(10,11,.662,.862,5,4));
	}
	dynTrackBridge->matchOffsets();
	dynTrackRails= new TrackShape;
	dynTrackRails->image= image;
	dynTrackRails->offsets.push_back(TrackShape::Offset(.7175,-.325));
	dynTrackRails->offsets.push_back(TrackShape::Offset(.7895,-.325));
	dynTrackRails->offsets.push_back(TrackShape::Offset(.7175,-.185));
	dynTrackRails->offsets.push_back(TrackShape::Offset(.7895,-.185));
	dynTrackRails->offsets.push_back(TrackShape::Offset(-.7175,-.325));
	dynTrackRails->offsets.push_back(TrackShape::Offset(-.7895,-.325));
	dynTrackRails->offsets.push_back(TrackShape::Offset(-.7175,-.185));
	dynTrackRails->offsets.push_back(TrackShape::Offset(-.7895,-.185));
	dynTrackRails->offsets.push_back(TrackShape::Offset(.7501,-.330));
	dynTrackRails->offsets.push_back(TrackShape::Offset(-.7501,-.330));
	dynTrackRails->offsets.push_back(TrackShape::Offset(.6785,-.170));
	dynTrackRails->offsets.push_back(TrackShape::Offset(.7535,-.187));
	dynTrackRails->offsets.push_back(TrackShape::Offset(.7535,-.187));
	dynTrackRails->offsets.push_back(TrackShape::Offset(.8285,-.170));
	dynTrackRails->offsets.push_back(TrackShape::Offset(-.6785,-.170));
	dynTrackRails->offsets.push_back(TrackShape::Offset(-.7535,-.187));
	dynTrackRails->offsets.push_back(TrackShape::Offset(-.7535,-.187));
	dynTrackRails->offsets.push_back(TrackShape::Offset(-.8285,-.170));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(0,1,-.9336,-.9883,-.5,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(2,0,-.8359,-.9336,-.5,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(1,3,-.9336,-.8359,-.5,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(5,4,-.9883,-.9336,-.5,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(4,6,-.9336,-.8359,-.5,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(7,5,-.8359,-.9336,-.5,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(10,11,-.793,-.8414,-.5,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(12,13,-.8414,-.793,-.5,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(15,14,-.793,-.8414,-.5,4));
	dynTrackRails->surfaces.push_back(
	  TrackShape::Surface(17,16,-.8414,-.793,-.5,4));
	dynTrackRails->matchOffsets();
	if (bermHeight > 0) {
		string path= rTexturesDir+dirSep+"acleantrackbase.ace";
		image= readCacheACEFile(path.c_str());
		dynTrackBerm= new TrackShape;
		dynTrackBerm->image= image;
		dynTrackBerm->offsets.push_back(TrackShape::Offset(
		  -2.75-1.5*bermHeight,bermHeight));
		dynTrackBerm->offsets.push_back(TrackShape::Offset(-2.75,.1));
		dynTrackBerm->offsets.push_back(TrackShape::Offset(2.75,.1));
		dynTrackBerm->offsets.push_back(TrackShape::Offset(
		  2.75+1.5*bermHeight,bermHeight));
		dynTrackBerm->surfaces.push_back(
		  TrackShape::Surface(0,1,0,.4,50,4));
		dynTrackBerm->surfaces.push_back(
		  TrackShape::Surface(1,2,.4,.6,50,4));
		dynTrackBerm->surfaces.push_back(
		  TrackShape::Surface(2,3,.6,1,50,4));
		dynTrackBerm->matchOffsets();
		dynTrackBerm->endVerts.push_back(TrackShape::EndVert(0,0,.1));
		dynTrackBerm->endVerts.push_back(TrackShape::EndVert(3,1,.1));
		dynTrackBerm->endVerts.push_back(TrackShape::EndVert(2,.6,.2));
		dynTrackBerm->endVerts.push_back(TrackShape::EndVert(1,.4,.2));
	}
	if (wireHeight > 0) {
		dynTrackWire= new TrackShape;
		float r= .015;
		dynTrackWire->offsets.push_back(
		  TrackShape::Offset(0,-wireHeight));
		dynTrackWire->offsets.push_back(
		  TrackShape::Offset(r,-wireHeight-r));
		dynTrackWire->offsets.push_back(
		  TrackShape::Offset(0,-wireHeight-2*r));
		dynTrackWire->offsets.push_back(
		  TrackShape::Offset(-r,-wireHeight-r));
		dynTrackWire->surfaces.push_back(
		  TrackShape::Surface(0,1,0,0,0,0));
		dynTrackWire->surfaces.push_back(
		  TrackShape::Surface(1,2,0,0,0,0));
		dynTrackWire->surfaces.push_back(
		  TrackShape::Surface(2,3,0,0,0,0));
		dynTrackWire->surfaces.push_back(
		  TrackShape::Surface(3,0,0,0,0,0));
		dynTrackWire->color= vsg::vec4(.2,.3,.2,1);
	}
	path= rTexturesDir+dirSep+"US_Track3s.ace";
	image= readCacheACEFile(path.c_str());
	if (!image) {
		path= gTexturesDir+dirSep+"US_Track3.ace";
		image= readCacheACEFile(path.c_str());
	}
	dynTrackTies= new TrackShape;
	dynTrackTies->image= image;
	dynTrackTies->offsets.push_back(TrackShape::Offset(-1.35,-.152));
	dynTrackTies->offsets.push_back(TrackShape::Offset(0,-.154));
	dynTrackTies->offsets.push_back(TrackShape::Offset(1.35,-.152));
	dynTrackTies->surfaces.push_back(
	  TrackShape::Surface(0,1,.6457,.375,5,4));
	dynTrackTies->surfaces.push_back(
	  TrackShape::Surface(1,2,.375,.1043,5,4));
	dynTrackTies->matchOffsets();
	return true;
}

struct Random {
	int value;
	Random(int seed=12345) { value= seed; };
	double next() {
		value= (value*2661+36979) % 175000;
		return value/(double)(175000-1);
	};
};

int addCrossTree(int vIndex, float w, float h, float scale,
  float x, float y, float z, vsg::ref_ptr<vsg::vec3Array>& verts,
  vsg::ref_ptr<vsg::vec2Array>& texCoords,
  vsg::ref_ptr<vsg::ushortArray>& indices)
{
	verts->at(vIndex)= vsg::vec3(-w/2*scale+x,y,z);
	verts->at(vIndex+1)= vsg::vec3(w/2*scale+x,y,z);
	verts->at(vIndex+2)= vsg::vec3(w/2*scale+x,h*scale+y,z);
	verts->at(vIndex+3)= vsg::vec3(-w/2*scale+x,h*scale+y,z);
	texCoords->at(vIndex)= vsg::vec2(0,1);
	texCoords->at(vIndex+1)= vsg::vec2(1,1);
	texCoords->at(vIndex+2)= vsg::vec2(1,0);
	texCoords->at(vIndex+3)= vsg::vec2(0,0);
	int ii= 3*vIndex;
	indices->set(ii++,0+vIndex);
	indices->set(ii++,1+vIndex);
	indices->set(ii++,2+vIndex);
	indices->set(ii++,0+vIndex);
	indices->set(ii++,2+vIndex);
	indices->set(ii++,3+vIndex);
	indices->set(ii++,0+vIndex);
	indices->set(ii++,2+vIndex);
	indices->set(ii++,1+vIndex);
	indices->set(ii++,0+vIndex);
	indices->set(ii++,3+vIndex);
	indices->set(ii++,2+vIndex);
	vIndex+= 4;
	verts->at(vIndex)= vsg::vec3(x,y,-w/2*scale+z);
	verts->at(vIndex+1)= vsg::vec3(x,y,w/2*scale+z);
	verts->at(vIndex+2)= vsg::vec3(x,h*scale+y,w/2*scale+z);
	verts->at(vIndex+3)= vsg::vec3(x,h*scale+y,-w/2*scale+z);
	texCoords->at(vIndex)= vsg::vec2(0,1);
	texCoords->at(vIndex+1)= vsg::vec2(1,1);
	texCoords->at(vIndex+2)= vsg::vec2(1,0);
	texCoords->at(vIndex+3)= vsg::vec2(0,0);
	indices->set(ii++,0+vIndex);
	indices->set(ii++,1+vIndex);
	indices->set(ii++,2+vIndex);
	indices->set(ii++,0+vIndex);
	indices->set(ii++,2+vIndex);
	indices->set(ii++,3+vIndex);
	indices->set(ii++,0+vIndex);
	indices->set(ii++,2+vIndex);
	indices->set(ii++,1+vIndex);
	indices->set(ii++,0+vIndex);
	indices->set(ii++,3+vIndex);
	indices->set(ii++,2+vIndex);
	vIndex+= 4;
	return vIndex;
}

vsg::ref_ptr<vsg::Node> MSTSRoute::makeForest(MSTSFileNode* forest,
  Tile* tile, MSTSFileNode* pos, MSTSFileNode* qdir)
{
	MSTSFileNode* treeTexture= forest->children->find("TreeTexture");
	MSTSFileNode* scaleRange= forest->children->find("ScaleRange");
	MSTSFileNode* area= forest->children->find("Area");
	MSTSFileNode* size= forest->children->find("TreeSize");
	MSTSFileNode* population= forest->children->find("Population");
	if (forest==NULL || pos==NULL || qdir==NULL || treeTexture==NULL ||
	  scaleRange==NULL || area==NULL || size==NULL || population==NULL) {
//		fprintf(stderr,"forest %p %p %p %p %p %p %p %p\n",forest,
//		  pos,qdir,treeTexture,scaleRange,area,size,population);
		return {};
	}
	float x0= 2048*(tile->x-centerTX);
	float z0= 2048*(tile->z-centerTZ);
	vsg::quat q(-atof(qdir->getChild(0)->value->c_str()),
	  -atof(qdir->getChild(1)->value->c_str()),
	  -atof(qdir->getChild(2)->value->c_str()),
	  atof(qdir->getChild(3)->value->c_str()));
	vsg::mat4 rot= vsg::rotate(q);
	vsg::vec3 center= vsg::vec3(atof(pos->getChild(0)->value->c_str()),
	  atof(pos->getChild(1)->value->c_str()),
	  atof(pos->getChild(2)->value->c_str()));
	Tile* t12= findTile(tile->x,tile->z-1);
	Tile* t21= findTile(tile->x+1,tile->z);
	Tile* t22= findTile(tile->x+1,tile->z-1);
	float a0= center[1];//getAltitude(center[0],center[2],tile,t12,t21,t22);
	float scale= atof(scaleRange->getChild(0)->value->c_str());
	float range= atof(scaleRange->getChild(1)->value->c_str());
	float areaW= atof(area->getChild(0)->value->c_str());
	float areaH= atof(area->getChild(1)->value->c_str());
	float w= atof(size->getChild(0)->value->c_str());
	float h= atof(size->getChild(1)->value->c_str());
	int pop= atoi(population->getChild(0)->value->c_str());
//	fprintf(stderr,"forest %s %.2f %.2f %.2f %.2f %.2f %.2f %d\n",
//	  treeTexture->getChild(0)->value->c_str(),
//	  scale,range,areaW,areaH,w,h,pop);
	string path= rTexturesDir+dirSep+treeTexture->getChild(0)->value->c_str();
	vsg::ref_ptr<vsg::Data> image= readCacheACEFile(path.c_str());
	if (!image)
		{};
	if (pop > 65536/8)
		pop= 65536/8;
	int numVert= 8*pop;
	int numInd= 3*numVert;
	vsg::ref_ptr<vsg::vec3Array> verts(new vsg::vec3Array(numVert));
	vsg::ref_ptr<vsg::vec2Array> texCoords(new vsg::vec2Array(numVert));
	vsg::ref_ptr<vsg::vec3Array> normals= vsg::vec3Array::create({vsg::vec3(0,1,0)});
	vsg::ref_ptr<vsg::vec4Array> colors= vsg::vec4Array::create({vsg::vec4(1,1,1,1)});
	auto indices= vsg::ushortArray::create(3*numVert);
	Track::Location loc;
	Track* track= trackMap[routeID];
	auto centerDist= sqrt(track->findLocation(center.x+x0,center.z+z0,&loc));
	auto radius= sqrt(areaW*areaW+areaH*areaH)+w/2;
	int vIndex= 0;
	Random random;
	int nh= (int)ceil(sqrt(pop*areaH/areaW));
	int nv= (int)ceil(pop/(double)nh);
	for (int i=0; i<nh; i++) {
		if (i==nh-1 && nv>pop)
			nv= pop;
//		fprintf(stderr,"forest %d %d %d %d\n",i,nh,nv,pop);
		for (int j=0; j<nv; j++) {
			float s= (i+.5+.9*(random.next()-.5))/(float)nh;
			float t= (j+.5+.9*(random.next()-.5))/(float)nv;
			float size= scale + (range-scale)*random.next();
			float x= (s-.5)*(areaW>size?areaW-size:0);
			float z= (t-.5)*(areaH>size?areaH-size:0);
			vsg::vec3 p= rot*vsg::vec3(x,0,z) + center;
			if (centerDist < radius) {
				float d= track->findLocation(p.x+x0,p.z+z0,&loc);
				if (size*w/2 > sqrt(d)-2)
					continue;
			}
			float a= getAltitude(p.x,p.z,tile,t12,t21,t22);
			vIndex= addCrossTree(vIndex,w,h,size,x,a-a0,z,
			  verts,texCoords,indices);
			if (vIndex >= numVert)
				break;
//			fprintf(stderr,"forest %d %d %f %f %d\n",i,j,s,t,pop);
			if (pop-- == 0)
				break;
		}
		if (vIndex >= numVert)
			break;
	}
	auto attributeArrays= vsg::DataList{verts,normals,texCoords,colors};
	auto vid= vsg::VertexIndexDraw::create();
	vid->assignArrays(attributeArrays);
	vid->assignIndices(indices);
	vid->indexCount= 3*vIndex;
	vid->instanceCount= 1;
	vid->firstIndex= 0;
	vid->vertexOffset= 0;
	vid->firstInstance= 0;
	auto stateGroup= vsg::StateGroup::create();
	stateGroup->addChild(vid);
//	auto shaderSet= vsg::createPhongShaderSet(vsgOptions);;
	auto shaderSet= getVegShaderSet(vsgOptions);;
	auto matValue= vsg::PhongMaterialValue::create();
	matValue->value().ambient= vsg::vec4(1,1,1,1);
	matValue->value().diffuse= vsg::vec4(1,1,1,1);
	matValue->value().specular= vsg::vec4(0,0,0,1);
	matValue->value().shininess= 0;
	auto sampler= vsg::Sampler::create();
	sampler->addressModeU= VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	sampler->addressModeV= VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	sampler->anisotropyEnable= VK_TRUE;
	sampler->maxAnisotropy= 16;
	vsgOptions->sharedObjects->share(sampler);
	auto gpConfig= vsg::GraphicsPipelineConfigurator::create(shaderSet);
	matValue->value().alphaMask= 1;
	matValue->value().alphaMaskCutoff= .6;
	gpConfig->shaderHints->defines.insert("VSG_ALPHA_TEST");
	gpConfig->assignTexture("diffuseMap",image,sampler);
	gpConfig->assignDescriptor("material",matValue);
	gpConfig->enableArray("vsg_Vertex",VK_VERTEX_INPUT_RATE_VERTEX,12);
	gpConfig->enableArray("vsg_Normal",VK_VERTEX_INPUT_RATE_INSTANCE,12);
	gpConfig->enableArray("vsg_TexCoord0",VK_VERTEX_INPUT_RATE_VERTEX,8);
	gpConfig->enableArray("vsg_Color",VK_VERTEX_INPUT_RATE_INSTANCE,16);
	if (vsgOptions->sharedObjects)
		vsgOptions->sharedObjects->share(gpConfig,
		  [](auto gpc) { gpc->init(); });
	else
		gpConfig->init();
	vsg::StateCommands commands;
	gpConfig->copyTo(commands,vsgOptions->sharedObjects);
	stateGroup->stateCommands.swap(commands);
	stateGroup->prototypeArrayState= gpConfig->getSuitableArrayState();
	return stateGroup;
}

vsg::ref_ptr<vsg::Node> MSTSRoute::makeTransfer(MSTSFileNode* transfer, string* filename,
  Tile* tile, MSTSFileNode* pos, MSTSFileNode* qdir)
{
	vsg::quat q(-atof(qdir->getChild(0)->value->c_str()),
	  -atof(qdir->getChild(1)->value->c_str()),
	  -atof(qdir->getChild(2)->value->c_str()),
	  atof(qdir->getChild(3)->value->c_str()));
	vsg::vec3 center= vsg::vec3(atof(pos->getChild(0)->value->c_str()),
	  atof(pos->getChild(1)->value->c_str()),
	  atof(pos->getChild(2)->value->c_str()));
	MSTSFileNode* wid= transfer->children->find("Width");
	MSTSFileNode* hgt= transfer->children->find("Height");
	float w= atof(wid->getChild(0)->value->c_str());
	float h= atof(hgt->getChild(0)->value->c_str());
	return makeTransfer(filename,tile,center,q,w,h);
}

vsg::ref_ptr<vsg::Node> MSTSRoute::makeTransfer(string* filename, Tile* tile,
  vsg::vec3 center, vsg::quat quat, float w, float h)
{
	float x0= 2048*(tile->x-centerTX);
	float z0= 2048*(tile->z-centerTZ);
	Tile* t12= findTile(tile->x,tile->z-1);
	Tile* t21= findTile(tile->x+1,tile->z);
	Tile* t22= findTile(tile->x+1,tile->z-1);
	float radius= std::sqrt(w*w + h*h)/2;
	int minX= (int)std::floor((center.x-radius)/8);
	int maxX= (int)std::ceil((center.x+radius)/8);
	int minZ= (int)std::floor((center.z-radius)/8);
	int maxZ= (int)std::ceil((center.z+radius)/8);
	vsg::mat4 rot= vsg::rotate(quat);
	if (rot(1,1) < 1) {
//		std::cerr<<"tquat "<<quat<<"\n";
//		std::cerr<<"trot "<<rot<<"\n";
		rot(1,1)= 1;
		rot(1,0)= 0;
		rot(1,2)= 0;
		rot(0,1)= 0;
		rot(2,1)= 0;
		auto a= atan2(rot(0,2),rot(0,0));
		rot(0,0)= cos(a);
		rot(0,2)= sin(a);
		rot(2,0)= -rot(0,2);
		rot(2,2)= rot(0,0);
//		std::cerr<<"trot "<<rot<<"\n";
	}
	vsg::mat3 invrot= vsg::inverse_3x3(rot);
//	std::cerr<<"tinvrot "<<invrot<<"\n";
	int nx= maxX-minX+1;
	int nz= maxZ-minZ+1;
	int nv= nx*nz;
	vsg::ref_ptr<vsg::vec3Array> verts(new vsg::vec3Array(nv));
	vsg::ref_ptr<vsg::vec2Array> texCoords(new vsg::vec2Array(nv));
	vsg::ref_ptr<vsg::vec3Array> normals(new vsg::vec3Array(nv));
	vsg::ref_ptr<vsg::vec4Array> colors= vsg::vec4Array::create({vsg::vec4(1,1,1,1)});
	auto indices= vsg::ushortArray::create(6*(nx-1)*(nz-1));
	int vi= 0;
	int ii= 0;
	for (int i=0; i<nx; i++) {
		for (int j=0; j<nz; j++) {
			float x= (i+minX)*8;
			float z= (j+minZ)*8;
			vsg::vec3 p= invrot*(vsg::vec3(x,0,z)-center);
			float y= getAltitude(x,z,tile,t12,t21,t22);
			verts->at(vi)= vsg::vec3(p.x,y-center.y+.01,p.z);
			float u= p.x/w + .5;
			float v= -p.z/h + .5;
			texCoords->at(vi)= vsg::vec2(u,v);
			auto normal= getNormal(x,z,tile,t12,t21,t22);
			normals->at(vi)= vsg::vec3(normal.x,normal.z,-normal.y);
			if (i<nx-1 && j<nz-1) {
				float a11= getAltitude(x+8,z+8,tile,t12,t21,t22);
				float a01= getAltitude(x,z+8,tile,t12,t21,t22);
				float a10= getAltitude(x+8,z,tile,t12,t21,t22);
				if (fabs(a11-y) < fabs(a10-a01)) {
					indices->set(ii++,vi);
					indices->set(ii++,vi+nz);
					indices->set(ii++,vi+nz+1);
					indices->set(ii++,vi+nz+1);
					indices->set(ii++,vi+1);
					indices->set(ii++,vi);
				} else {
					indices->set(ii++,vi);
					indices->set(ii++,vi+nz);
					indices->set(ii++,vi+1);
					indices->set(ii++,vi+1);
					indices->set(ii++,vi+nz);
					indices->set(ii++,vi+nz+1);
				}
			}
			vi++;
		}
	}
	string path= rTexturesDir+dirSep+(*filename);
	vsg::ref_ptr<vsg::Data> image= readCacheACEFile(path.c_str(),false,true);
	if (!image)
		return {};
	auto attributeArrays= vsg::DataList{verts,normals,texCoords,colors};
	auto vid= vsg::VertexIndexDraw::create();
	vid->assignArrays(attributeArrays);
	vid->assignIndices(indices);
	vid->indexCount= indices->size();
	vid->instanceCount= 1;
	vid->firstIndex= 0;
	vid->vertexOffset= 0;
	vid->firstInstance= 0;
	auto stateGroup= vsg::StateGroup::create();
	stateGroup->addChild(vid);
	auto shaderSet= vsg::createPhongShaderSet(vsgOptions);;
	auto matValue= vsg::PhongMaterialValue::create();
	matValue->value().ambient= vsg::vec4(1,1,1,1);
	matValue->value().diffuse= vsg::vec4(1,1,1,1);
	matValue->value().specular= vsg::vec4(0,0,0,1);
	matValue->value().shininess= 0;
	auto sampler= vsg::Sampler::create();
	sampler->addressModeU= VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
	sampler->addressModeV= VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
	sampler->borderColor= VK_BORDER_COLOR_INT_TRANSPARENT_BLACK;
	sampler->anisotropyEnable= VK_TRUE;
	sampler->maxAnisotropy= 16;
	vsgOptions->sharedObjects->share(sampler);
	auto gpConfig= vsg::GraphicsPipelineConfigurator::create(shaderSet);
	matValue->value().alphaMask= 1;
	matValue->value().alphaMaskCutoff= .6;
	gpConfig->shaderHints->defines.insert("VSG_ALPHA_TEST");
	gpConfig->assignTexture("diffuseMap",image,sampler);
	gpConfig->assignDescriptor("material",matValue);
	gpConfig->enableArray("vsg_Vertex",VK_VERTEX_INPUT_RATE_VERTEX,12);
	gpConfig->enableArray("vsg_Normal",VK_VERTEX_INPUT_RATE_VERTEX,12);
	gpConfig->enableArray("vsg_TexCoord0",VK_VERTEX_INPUT_RATE_VERTEX,8);
	gpConfig->enableArray("vsg_Color",VK_VERTEX_INPUT_RATE_INSTANCE,16);
	if (vsgOptions->sharedObjects)
		vsgOptions->sharedObjects->share(gpConfig,
		  [](auto gpc) { gpc->init(); });
	else
		gpConfig->init();
	vsg::StateCommands commands;
	gpConfig->copyTo(commands,vsgOptions->sharedObjects);
	stateGroup->stateCommands.swap(commands);
	stateGroup->prototypeArrayState= gpConfig->getSuitableArrayState();
	auto mt= vsg::MatrixTransform::create();
	mt->matrix= vsg::dmat4(1,0,0,0, 0,0,1,0, 0,1,0,0, center.x+x0,center.z+z0,center.y,1) * vsg::dmat4(rot);
	mt->addChild(stateGroup);
	return mt;
}

//	makes a 3D model for water in a tile
void MSTSRoute::makeWater(Tile* tile, float dl, const char* texture,
  int renderBin)
{
//	fprintf(stderr,"makeWater %d %f\n",drawWater,tile->swWaterLevel);
//	for (int i=0; i<256; i++)
//		fprintf(stderr," %x\n",tile->patches[i].flags);
	if (!drawWater || tile->swWaterLevel==-1e10)
		return;
	int npw= 0;
	for (int i=0; i<256; i++)
		if ((tile->patches[i].flags&0xc0) != 0)
			npw++;
	if (npw == 0)
		return;
	fprintf(stderr,"makeWater %p %d %f sw=%f se=%f ne=%f nw=%f\n",
	  tile,npw,dl,tile->swWaterLevel,tile->seWaterLevel,
	  tile->neWaterLevel,tile->nwWaterLevel);
	int nv= 4*npw;
	int ni= 6*npw;
	vsg::ref_ptr<vsg::vec3Array> verts(new vsg::vec3Array(nv));
	vsg::ref_ptr<vsg::vec2Array> texCoords(new vsg::vec2Array(nv));
	vsg::ref_ptr<vsg::vec3Array> normals= vsg::vec3Array::create({vsg::vec3(0,0,1)});
	vsg::ref_ptr<vsg::vec4Array> colors= vsg::vec4Array::create({vsg::vec4(1,1,1,1)});
	auto indices= vsg::ushortArray::create(ni);
	float x0= 2048*(float)(tile->x-centerTX);
	float z0= 2048*(float)(tile->z-centerTZ);
	int vi= 0;
	int ii= 0;
	for (int i=0; i<16; i++) {
		for (int j=0; j<16; j++) {
			Patch* patch= &tile->patches[i*16+j];
			if ((patch->flags&0xc0) == 0)
				continue;
			float x= x0 + 128*(j-8);
			float z= z0 + 128*(8-i);
//			fprintf(stderr,"patch flags %d %d %x %f %f %f %f %f\n",
//			  i,j,patch->flags,x-x0,z-z0,
//			  patch->centerX,patch->centerZ,
//			  tile->getWaterLevel(i,j));
			verts->at(vi)= vsg::vec3(x,z,tile->getWaterLevel(i,j)+dl);
			verts->at(vi+1)= vsg::vec3(x,z-128,tile->getWaterLevel(i+1,j)+dl);
			verts->at(vi+2)= vsg::vec3(x+128,z-128,tile->getWaterLevel(i+1,j+1)+dl);
			verts->at(vi+3)= vsg::vec3(x+128,z,tile->getWaterLevel(i,j+1)+dl);
			texCoords->at(vi)= vsg::vec2(.05,.05);
			texCoords->at(vi+1)= vsg::vec2(.05,.95);
			texCoords->at(vi+2)= vsg::vec2(.95,.95);
			texCoords->at(vi+3)= vsg::vec2(.95,.05);
			indices->set(ii++,vi);
			indices->set(ii++,vi+1);
			indices->set(ii++,vi+2);
			indices->set(ii++,vi);
			indices->set(ii++,vi+2);
			indices->set(ii++,vi+3);
			vi+= 4;
		}
	}
	string envDir= routeDir+dirSep+"ENVFILES";
	string envTexDir= envDir+dirSep+"TEXTURES";
	string path= envTexDir+dirSep+texture;
	vsg::ref_ptr<vsg::Data> image= readCacheACEFile(path.c_str());
	if (!image)
		return;
	auto attributeArrays= vsg::DataList{verts,normals,texCoords,colors};
	auto vid= vsg::VertexIndexDraw::create();
	vid->assignArrays(attributeArrays);
	vid->assignIndices(indices);
	vid->indexCount= indices->size();
	vid->instanceCount= 1;
	vid->firstIndex= 0;
	vid->vertexOffset= 0;
	vid->firstInstance= 0;
	auto stateGroup= vsg::StateGroup::create();
	stateGroup->addChild(vid);
	auto shaderSet= vsg::createPhongShaderSet(vsgOptions);;
	auto matValue= vsg::PhongMaterialValue::create();
	matValue->value().ambient= vsg::vec4(1,1,1,1);
	matValue->value().diffuse= vsg::vec4(1,1,1,1);
	matValue->value().specular= vsg::vec4(0,0,0,1);
	matValue->value().shininess= 0;
	auto sampler= vsg::Sampler::create();
	sampler->addressModeU= VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	sampler->addressModeV= VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	sampler->anisotropyEnable= VK_TRUE;
	sampler->maxAnisotropy= 16;
	vsgOptions->sharedObjects->share(sampler);
	auto gpConfig= vsg::GraphicsPipelineConfigurator::create(shaderSet);
	gpConfig->assignTexture("diffuseMap",image,sampler);
	gpConfig->assignDescriptor("material",matValue);
	if (renderBin > 0) {
		vsg::ColorBlendState::ColorBlendAttachments cbas;
		VkPipelineColorBlendAttachmentState cba= {};
		cba.colorWriteMask= VK_COLOR_COMPONENT_R_BIT |
		  VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
		  VK_COLOR_COMPONENT_A_BIT;
		cbas.push_back(cba);
		auto colorBlendState= vsg::ColorBlendState::create(cbas);
		colorBlendState->configureAttachments(true);
		gpConfig->pipelineStates.push_back(colorBlendState);
	}
	gpConfig->enableArray("vsg_Vertex",VK_VERTEX_INPUT_RATE_VERTEX,12);
	gpConfig->enableArray("vsg_Normal",VK_VERTEX_INPUT_RATE_INSTANCE,12);
	gpConfig->enableArray("vsg_TexCoord0",VK_VERTEX_INPUT_RATE_VERTEX,8);
	gpConfig->enableArray("vsg_Color",VK_VERTEX_INPUT_RATE_INSTANCE,16);
	if (vsgOptions->sharedObjects)
		vsgOptions->sharedObjects->share(gpConfig,
		  [](auto gpc) { gpc->init(); });
	else
		gpConfig->init();
	vsg::StateCommands commands;
	gpConfig->copyTo(commands,vsgOptions->sharedObjects);
	stateGroup->stateCommands.swap(commands);
	stateGroup->prototypeArrayState= gpConfig->getSuitableArrayState();
	auto depthSorted= vsg::DepthSorted::create();
	depthSorted->binNumber= renderBin;
	depthSorted->bound.set(x0,z0,tile->swWaterLevel,1024);
	depthSorted->child= stateGroup;
	tile->models->addChild(depthSorted);
}

float MSTSRoute::Tile::getWaterLevel(int i, int j)
{
	float x= 1-.0625*j;
	float z= .0625*i;
//	fprintf(stderr,"wl %d %d %f %f %f\n",i,j,x,z,
//	  x*(1-z)*nwWaterLevel + x*z*swWaterLevel +
//	  (1-x)*z*seWaterLevel + (1-x)*(1-z)*neWaterLevel);
	return x*(1-z)*nwWaterLevel + x*z*swWaterLevel +
	  (1-x)*z*seWaterLevel + (1-x)*(1-z)*neWaterLevel;
}

MstsWorldReader::MstsWorldReader()
{
}

bool MstsWorldReader::getFeatures(Features& features) const
{
	features.extensionFeatureMap[".world"]=
	  static_cast<vsg::ReaderWriter::FeatureMask>(READ_FILENAME);
	return true;
}

vsg::ref_ptr<vsg::Object> MstsWorldReader::read(
  const vsg::Path& filename, vsg::ref_ptr<const vsg::Options> options) const
{
	if (!mstsRoute)
		return {};
	const auto ext= vsg::lowerCaseFileExtension(filename);
	if (ext != ".world")
		return {};
	auto i= mstsRoute->terrainTileMap.find(
	  filename.string().substr(0,9).c_str());
	if (i == mstsRoute->terrainTileMap.end())
		return {};
	auto tile= i->second;
	if (!tile->models)
		mstsRoute->loadModels(tile);
	return tile->models;
}
