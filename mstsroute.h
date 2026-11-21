//	class for managing/reading MSTS route information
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
#ifndef MSTSROUTE_H
#define MSTSROUTE_H

struct TrackShape;
struct Event;
struct MSTSSignal;
struct Track;
struct TrackDB;
struct MSTSFileNode;
struct LooseConsist;
struct AnimModelInfo;
struct RailCarDef;

#include <mutex>
#include <set>

#include "animation.h"
#include "track.h"
#include "ghproj.h"
#include "activity.h"
#include "tsection.h"

struct MSTSRoute {
	std::string mstsDir;
	std::string routeID;
	std::string dirSep;
	std::string routeDir;
	std::string fileName;
	std::string gShapesDir;
	std::string gTexturesDir;
	std::string tilesDir;
	std::string terrtexDir;
	std::string worldDir;
	std::string rShapesDir;
	std::string rTexturesDir;
	std::string trainsetDir;
	std::string activityName;
	std::string consistName;
	std::string skyImage;
	int centerTX;
	int centerTZ;
	float centerLat;
	float centerLong;
	double cosCenterLat;
	TSection tSection;
	struct Patch {
		int flags;
		short texIndex;
		float u0;
		float v0;
		float dudx;
		float dudz;
		float dvdx;
		float dvdz;
		float centerX;
		float centerZ;
	};
	typedef std::map<int,Track::SwVertex*> SwVertexMap;
	struct Tile {
		int x;
		int z;
		int nSamples;
		int nPatches;
		float floor;
		float scale;
		float sampleSize;
		float swWaterLevel;
		float seWaterLevel;
		float neWaterLevel;
		float nwWaterLevel;
		std::string tFilename;
		vsg::ref_ptr<vsg::Group> models;
		vsg::ref_ptr<vsg::Group> terrModel;
		vsg::PagedLOD* plod;
		unsigned short* terrainY;
		unsigned char* terrainF;
		Patch patches[256];
		SwVertexMap swVertexMap;
		std::vector<std::string> textures;
		std::vector<std::string> microTextures;
		float microTexUVMult;
		void freeTerrain();
		Tile(int tx, int tz) {	
			x= tx;
			z= tz;
			terrainY= nullptr;
			terrainF= nullptr;
			models= NULL;
			terrModel= NULL;
			microTexUVMult= 32;
		};
		float getWaterLevel(int i, int j);
		int sampleIndex(int i, int j) {
			return i*nSamples+j;
		}
		float getAltitude(int i, int j) {
			return floor + scale*terrainY[sampleIndex(i,j)];
		}
		unsigned char getFlags(int i, int j) {
			return terrainF[sampleIndex(i,j)];
		}
	};
	int tileID(int tx, int tz) {
		return ((0xffff&tx)<<16) + (0xffff&tz);
	};
	struct TrackSection {
		float dist;
		float radius;
		TrackSection(float d, float r) {
			dist= d;
			radius= r;
		}
	};
	typedef std::vector<TrackSection> TrackSections;
	typedef std::map<int,Tile*> TileMap;
	typedef std::map<std::string,Tile*> TerrainTileMap;
	TileMap tileMap;
	TerrainTileMap terrainTileMap;
	typedef std::map<std::string,AnimModelInfo*> AnimModelMap;
	AnimModelMap staticModelMap;
	AnimModelMap trackModelMap;
	TrackShape* dynTrackBase;
	TrackShape* dynTrackRails;
	TrackShape* dynTrackWire;
	TrackShape* dynTrackBerm;
	TrackShape* dynTrackBridge;
	TrackShape* dynTrackTies;
	float bermHeight;
	float wireHeight;
	bool bridgeBase;
	bool srDynTrack;
	bool ustDynTrack;
	bool wireTerrain;
	bool shadowAll;
	bool useMicroTex;
	int weather;
	std::string wireModelsDir;
	bool ignoreHiddenTerrain;
	vsg::ref_ptr<vsg::Switch> trackLines;
	vsg::ref_ptr<vsg::Switch> trackLabels;
	vsg::ref_ptr<vsg::MatrixTransform> skyBox;
	vsg::ref_ptr<vsg::Switch> skyBoxSwitch;
	typedef std::map<int,Event*> EventMap;
	EventMap eventMap;
	MSTSRoute(const char* mstsDir, const char* routeID);
	static MSTSRoute* createRoute(std::string tdbPath);
	~MSTSRoute();
	void findCenter(TrackDB* trackDB);
	double convX(int tx, float x) {
		return 2048*(double)(tx-centerTX) + x;
	}
	double convZ(int tz, float z) {
		return 2048*(double)(tz-centerTZ) + z;
	}
	GHProjection ghProj;
	void ll2xy(double lat, double lng, double* x, double *y);
	void xy2ll(double lat, double lng, double* x, double *y);
	void makeTrack();
	void addSwitchStands(double offset, double zoffset,
	  vsg::Node* model, vsg::Group* rootNode, double poffset);
	void adjustWater(int setTerrain);
	const char* tFile(int x, int z);
	void tFileToXZ(char* filename, int *xp, int * zp);
	void readTiles();
	int readTFile(const char* path, Tile* tile);
	void readTerrain(Tile* tile);
	void writeTerrain(Tile* tile);
	Tile* findTile(int tx, int tz);
	void makeTileMap(vsg::Group* root);
	void loadModels(Tile* tile);
	std::mutex loadMutex;
	int readBinWFile(const char* filename, Tile* tile, float x0, float z0);
	void loadTerrainData(Tile* tile);
	vsg::ref_ptr<vsg::Node> loadTrackModel(std::string* filename, Track::SwVertex* sw, int shapeIdx);
	vsg::ref_ptr<vsg::Node> makeWireModel(int shapeIdx);
	void overrideTrackModel(std::string& shapename, std::string& model);
	vsg::ref_ptr<vsg::Node> loadStaticModel(std::string* filename,
	  MSTSSignal* signal=NULL, bool isLeverlCr= false);
	vsg::ref_ptr<vsg::Node> loadHazardModel(std::string* filename);
	vsg::Node* attachSwitchStand(Tile* tile, vsg::Node* model,
	  double x, double y, double z);
	void cleanStaticModelMap();
	vsg::ref_ptr<vsg::Node> makeDynTrack(MSTSFileNode* dynTrack);
	vsg::ref_ptr<vsg::Node> makeDynTrack(TrackSections& trackSections,bool bridge);
	vsg::ref_ptr<vsg::Node> makeTransfer(MSTSFileNode* transfer, std::string* filename,
	  Tile* tile, MSTSFileNode* pos, MSTSFileNode* qdir);
	vsg::ref_ptr<vsg::Node> makeTransfer(std::string* filename, Tile* tile,
	  vsg::vec3 center, vsg::quat quat, float w, float h);
	vsg::ref_ptr<vsg::Node> makeForest(MSTSFileNode* transfer,
	  Tile* tile, MSTSFileNode* pos, MSTSFileNode* qdir);
	void makeTerrainModel(Tile* tile);
	void makeWater(Tile* tile, float dl, const char* texture,
	  int renderBin);
	bool makeDynTrackShapes();
	bool makeSRDynTrackShapes();
	bool makeUSTDynTrackShapes();
	void createWater(float waterLevel);
	void saveShoreMarkers(const char* filename);
	int drawWater;
	float waterLevelDelta;
	void makeTerrainPatches(Tile* tile);
	vsg::ref_ptr<vsg::StateGroup> makePatch(Patch* patch, int i0, int j0,
	  Tile* tile, Tile* t12, Tile* t21, Tile* t22);
	vsg::Geometry* loadPatchGeoFile(Patch* patch, int i0, int j0,
	  Tile* tile);
	float getAltitude(int i, int j, Tile* tile,
	  Tile* t12, Tile* t21, Tile* t22);
	float getAltitude(float x, float z, Tile* tile,
	  Tile* t12, Tile* t21, Tile* t22);
	int getNormalIndex(int i, int j, Tile* tile,
	  Tile* t12, Tile* t21, Tile* t22);
	vsg::vec3 getNormal(int i, int j, Tile* tile,
	  Tile* t12, Tile* t21, Tile* t22);
	vsg::vec3 getNormal(float x, float z, Tile* tile,
	  Tile* t12, Tile* t21, Tile* t22);
	bool getVertexHidden(int i, int j, Tile* tile,
	  Tile* t12, Tile* t21, Tile* t22);
	std::vector<vsg::vec3> terrainNormals;
	void loadActivity(vsg::Group* root, int activityFlags);
	void loadConsist(LooseConsist* consist, vsg::Group* root);
	void loadExploreConsist(vsg::Group* root);
	void loadSave(vsg::Group* root);
	Track::Path* loadPath(std::string filename, bool align);
	Track::Path* loadService(std::string filename, vsg::Group* root,
	  bool player, int id);
	bool signalSwitchStands;
	bool createSignals;
	void initSignals();
	MSTSSignal* findSignalInfo(MSTSFileNode* node, Tile* tile);
	float getWaterDepth(double x, double y);
	std::vector<double> ignorePolygon;
	std::multimap<std::string,vsg::dvec3> ignoreShapeMap;
	bool ignoreShape(std::string* filename, double x, double y, double z);
	vsg::ref_ptr<vsg::Switch> createTrackLines();
	vsg::ref_ptr<vsg::MatrixTransform> createSkyBox();
	vsg::ref_ptr<vsg::Options> vsgOptions;
	vsg::ref_ptr<vsg::Font> font;
	void saveState(std::string filename);
	RailCarDef* loadRailCarDef(std::string& dir, std::string& file);
	std::vector<StationStop> playerStops;
	void readTrkFile();
};
extern MSTSRoute* mstsRoute;

#include <vsg/io/ReaderWriter.h>

class MstsRouteReader : public vsg::Inherit<vsg::CompositeReaderWriter,
  MstsRouteReader>
{
public:
	MstsRouteReader();
	vsg::ref_ptr<vsg::Object> read(const vsg::Path& filename,
	  vsg::ref_ptr<const vsg::Options> options= {}) const override;
	bool getFeatures(Features& features) const override;
};

class MstsTerrainReader : public vsg::Inherit<vsg::CompositeReaderWriter,
  MstsTerrainReader>
{
public:
	MstsTerrainReader();
	vsg::ref_ptr<vsg::Object> read(const vsg::Path& filename,
	  vsg::ref_ptr<const vsg::Options> options= {}) const override;
	bool getFeatures(Features& features) const override;
};

class MstsWorldReader : public vsg::Inherit<vsg::CompositeReaderWriter,
  MstsWorldReader>
{
public:
	MstsWorldReader();
	vsg::ref_ptr<vsg::Object> read(const vsg::Path& filename,
	  vsg::ref_ptr<const vsg::Options> options= {}) const override;
	bool getFeatures(Features& features) const override;
};

#endif
