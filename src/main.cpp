// MountainFlight: C++20 / raylib 6.2 / Jolt Physics 5.6
// The endless local terrain (terrain.cpp) is tangent to the visual (non-colliding) spherical planet.
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include "flight.h"
#include "parallel.h"
#include "ship.h"
#include "terrain.h"

#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/Shape/HeightFieldShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <random>
#include <stdexcept>
#include <vector>

#if defined(_WIN32)
// Ask laptops with two GPUs to run the game on the fast one (NVIDIA Optimus / AMD PowerXpress).
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

namespace {
constexpr float PLANET_RADIUS = 6000.0f;
constexpr float CLOUD_ALTITUDE = 1500.0f;
constexpr float SHIP_RADIUS = 12.0f; // The collision ball. The engines just fit inside it; the nose sticks out.
constexpr float PI_F = 3.14159265358979323846f;

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
float smooth(float a, float b, float x) {
    float t = clamp01((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}
float lerp(float a, float b, float t) { return a + (b - a) * t; }
Color mixColor(Color a, Color b, float t) {
    t = clamp01(t);
    return { static_cast<unsigned char>(lerp(a.r, b.r, t)),
             static_cast<unsigned char>(lerp(a.g, b.g, t)),
             static_cast<unsigned char>(lerp(a.b, b.b, t)),
             static_cast<unsigned char>(lerp(a.a, b.a, t)) };
}
uint32_t hash2(int x, int z, uint32_t seed = 0x1A2B3C4Du) {
    uint32_t h = uint32_t(x) * 0x9e3779b1u ^ uint32_t(z) * 0x85ebca6bu ^ seed;
    h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
    return h;
}
float random01(int x, int y, uint32_t seed=0x1A2B3C4Du) {
    return float(hash2(x,y,seed) & 0x00ffffffu) / 16777215.0f;
}
float noise2(float x, float z, uint32_t seed=0x1A2B3C4Du) {
    int ix = int(std::floor(x)); int iz = int(std::floor(z));
    float fx = x - float(ix), fz = z - float(iz);
    fx = fx * fx * (3 - 2 * fx); fz = fz * fz * (3 - 2 * fz);
    float a = lerp(random01(ix,iz,seed),random01(ix+1,iz,seed),fx);
    float b = lerp(random01(ix,iz+1,seed),random01(ix+1,iz+1,seed),fx);
    return lerp(a,b,fz);
}
float fbm(float x, float z, int octaves=5) {
    float v = 0, amp = 0.5f, norm = 0;
    for (int i=0; i<octaves; ++i) {
        v += noise2(x,z,0xA1B2u+uint32_t(i)*79u)*amp;
        norm += amp; amp *= 0.5f; x*=2.02f; z*=2.02f;
    }
    return v/norm;
}

// Jolt broadphase and object collision layers.
namespace Layers { constexpr JPH::ObjectLayer STATIC=0; constexpr JPH::ObjectLayer SHIP=1; }
namespace BPLayers { constexpr JPH::BroadPhaseLayer STATIC{0}; constexpr JPH::BroadPhaseLayer MOVING{1}; }
class BroadLayers final : public JPH::BroadPhaseLayerInterface {
public:
    JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override {
        return layer == Layers::STATIC ? BPLayers::STATIC : BPLayers::MOVING;
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char *GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override {
        return layer == BPLayers::STATIC ? "STATIC" : "MOVING";
    }
#endif
};
class PairFilter final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer a,JPH::ObjectLayer b) const override {
        return a==Layers::SHIP || b==Layers::SHIP;
    }
};
class BroadFilter final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer layer,JPH::BroadPhaseLayer broad) const override {
        return layer==Layers::SHIP || broad==BPLayers::MOVING;
    }
};
class FlightPhysics {
    const Terrain& terrain;
    // Collision uses every second height sample (8 m), which is enough for a ship this big. The sea is solid too.
    // The map is split into tiles so that all processor cores can prepare them together.
    static constexpr int COLLISION_STRIDE=2;
    static constexpr int TILES=8;
    static constexpr int TILE_CELLS=TERRAIN_GRID/COLLISION_STRIDE/TILES;
    BroadLayers broadLayers;
    PairFilter pairFilter;
    BroadFilter broadFilter;
    JPH::PhysicsSystem system;
    JPH::TempAllocatorImpl allocator{16*1024*1024};
    JPH::JobSystemThreadPool jobs{JPH::cMaxPhysicsJobs,JPH::cMaxPhysicsBarriers,2};
    JPH::BodyID ship;
    Vector3 previous{}; // Position one step ago, for smooth drawing between steps.
    std::vector<JPH::BodyID> ground;
public:
    int rescues=0; // How often the safety net in step() was needed.
    FlightPhysics(const Terrain& world, Vector3 start) : terrain(world) {
        system.Init(1024,0,1024,1024,broadLayers,broadFilter,pairFilter);
        system.SetGravity(JPH::Vec3::sZero());
        // Sweep the ship at every flight speed. By default Jolt only does so above 450 m/s for this size, and
        // since the controls push into the ground on every step, slower flight could be forced through it.
        JPH::PhysicsSettings settings=system.GetPhysicsSettings();
        settings.mLinearCastThreshold=0.1f;
        system.SetPhysicsSettings(settings);
        JPH::BodyInterface& bodies=system.GetBodyInterface();
        const float spacing=COLLISION_STRIDE*TERRAIN_STEP,tileSize=TILE_CELLS*spacing;
        std::vector<JPH::ShapeSettings::ShapeResult> shapes(size_t(TILES*TILES));
        parallelFor(TILES*TILES,[&](int i) {
            const int samples=TILE_CELLS+8; // A little overlap, so that there is no gap between tiles.
            const std::vector<float> heights=terrain.collisionHeights(i%TILES*TILE_CELLS*COLLISION_STRIDE,i/TILES*TILE_CELLS*COLLISION_STRIDE,samples,COLLISION_STRIDE);
            JPH::HeightFieldShapeSettings settings(heights.data(),JPH::Vec3::sZero(),JPH::Vec3(spacing,1,spacing),JPH::uint32(samples));
            settings.mBlockSize=8;
            settings.SetEmbedded();
            shapes[size_t(i)]=settings.Create();
        });
        for(const auto& shape:shapes) if(shape.HasError()) throw std::runtime_error(shape.GetError().c_str());
        // One copy of the map, plus one tile more on every side. The ship is wrapped back inside after every step.
        for(int z=-TILES/2-1;z<=TILES/2;++z) for(int x=-TILES/2-1;x<=TILES/2;++x) {
            const auto& shape=shapes[size_t((z&(TILES-1))*TILES+(x&(TILES-1)))];
            ground.push_back(bodies.CreateAndAddBody(JPH::BodyCreationSettings(shape.Get(),JPH::RVec3(float(x)*tileSize,0,float(z)*tileSize),
                JPH::Quat::sIdentity(),JPH::EMotionType::Static,Layers::STATIC),JPH::EActivation::DontActivate));
        }
        system.OptimizeBroadPhase();
        JPH::SphereShapeSettings shipShape(SHIP_RADIUS);
        shipShape.SetEmbedded(); // Stack-allocated: stops Jolt ref counting from deleting it.
        JPH::BodyCreationSettings shipBody(&shipShape,
            JPH::RVec3(start.x,start.y,start.z),JPH::Quat::sIdentity(),
            JPH::EMotionType::Dynamic,Layers::SHIP);
        shipBody.mMaxLinearVelocity=FlightControls::MAX_SPEED*1.01f; // Jolt stops at 500 m/s by default.
        shipBody.mGravityFactor=0.0f;
        shipBody.mMotionQuality=JPH::EMotionQuality::LinearCast;
        shipBody.mLinearDamping=0.0f;
        shipBody.mAngularDamping=0.0f;
        shipBody.mFriction=0.05f;
        shipBody.mRestitution=0.0f;
        ship=bodies.CreateAndAddBody(shipBody,JPH::EActivation::Activate);
        previous=start;
    }
    ~FlightPhysics() {
        auto& bi=system.GetBodyInterface();
        bi.RemoveBody(ship); bi.DestroyBody(ship);
        for(JPH::BodyID id:ground) { bi.RemoveBody(id); bi.DestroyBody(id); }
    }
    void reset(Vector3 p) {
        auto& bi=system.GetBodyInterface();
        bi.SetPosition(ship,JPH::RVec3(p.x,p.y,p.z),JPH::EActivation::Activate);
        bi.SetLinearVelocity(ship,JPH::Vec3::sZero());
        previous=p;
    }
    void step(Vector3 velocity) {
        previous=position();
        auto& bi=system.GetBodyInterface();
        bi.SetLinearVelocity(ship,JPH::Vec3(velocity.x,velocity.y,velocity.z));
        system.Update(1.0f/60.0f,1,&allocator,&jobs);
        // The world repeats, so moving by exactly one period is invisible.
        Vector3 p=position();
        // A safety net: in a narrow gap the ship can, very rarely, be squeezed through the ground. Put it back on top.
        const float surface=terrain.heightAt(p.x,p.z);
        if(p.y<surface) {
            p.y=surface+SHIP_RADIUS;
            bi.SetPosition(ship,JPH::RVec3(p.x,p.y,p.z),JPH::EActivation::Activate);
            ++rescues;
        }
        const float x=wrapCoordinate(p.x),z=wrapCoordinate(p.z);
        if(x!=p.x||z!=p.z) {
            bi.SetPosition(ship,JPH::RVec3(x,p.y,z),JPH::EActivation::Activate);
            previous.x+=x-p.x;previous.z+=z-p.z;
        }
    }
    // t is how far the frame is between the last two steps, 0 to 1.
    Vector3 smoothPosition(float t) { return Vector3Lerp(previous,position(),t); }
    Vector3 position() {
        JPH::RVec3 p=system.GetBodyInterface().GetPosition(ship);
        return {float(p.GetX()),float(p.GetY()),float(p.GetZ())};
    }
};

// The world seen from high up: the map wrapped around a sphere, turned so that the ship's position is on top.
struct Planet {
    Model model{};
    explicit Planet(Texture2D map) {
        constexpr int AROUND=128,UP=64;
        Mesh mesh{};
        mesh.vertexCount=(AROUND+1)*(UP+1);mesh.triangleCount=AROUND*UP*2;
        mesh.vertices=static_cast<float*>(MemAlloc(unsigned(mesh.vertexCount)*3*sizeof(float)));
        mesh.texcoords=static_cast<float*>(MemAlloc(unsigned(mesh.vertexCount)*2*sizeof(float)));
        mesh.indices=static_cast<unsigned short*>(MemAlloc(unsigned(mesh.triangleCount)*3*sizeof(unsigned short)));
        int v=0,k=0;
        for(int j=0;j<=UP;++j) for(int i=0;i<=AROUND;++i,++v) {
            const float lon=(float(i)/AROUND-0.5f)*2*PI_F,lat=(float(j)/UP-0.5f)*PI_F;
            const Vector3 p=Vector3Scale({std::cos(lat)*std::sin(lon),std::sin(lat),std::cos(lat)*std::cos(lon)},PLANET_RADIUS);
            mesh.vertices[v*3]=p.x;mesh.vertices[v*3+1]=p.y;mesh.vertices[v*3+2]=p.z;
            mesh.texcoords[v*2]=-lon/(2*PI_F);mesh.texcoords[v*2+1]=lat/PI_F; // East is -X on the map.
            if(i<AROUND&&j<UP) for(int n:{v,v+1,v+AROUND+1,v+1,v+AROUND+2,v+AROUND+1}) mesh.indices[k++]=static_cast<unsigned short>(n);
        }
        UploadMesh(&mesh,false);
        model=LoadModelFromMesh(mesh);
        model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture=map;
    }
    ~Planet() {
        // The terrain owns the map: detach it so that UnloadModel leaves it alone.
        model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture={};
        UnloadModel(model);
    }
    Planet(const Planet&)=delete; Planet& operator=(const Planet&)=delete;
    void draw(Vector3 ship,float visibility) {
        const float lon=-ship.x/TERRAIN_PERIOD*2*PI_F,lat=ship.z/TERRAIN_PERIOD*PI_F;
        const Vector3 east{std::cos(lon),0,-std::sin(lon)};
        const Vector3 north{-std::sin(lat)*std::sin(lon),std::cos(lat),-std::sin(lat)*std::cos(lon)};
        const Vector3 up{std::cos(lat)*std::sin(lon),std::sin(lat),std::cos(lat)*std::cos(lon)};
        Matrix m=MatrixIdentity();
        m.m0=-east.x;m.m4=-east.y;m.m8=-east.z;
        m.m1=up.x;m.m5=up.y;m.m9=up.z;
        m.m2=north.x;m.m6=north.y;m.m10=north.z;
        model.transform=m;
        DrawModel(model,{ship.x,-PLANET_RADIUS,ship.z},1.0f,Fade(WHITE,visibility));
    }
};

// Clouds are soft camera-facing puffs, placed on a grid that repeats together with the terrain.
class Clouds {
    static constexpr int CELLS=128; // Per terrain period.
    static constexpr float CELL=TERRAIN_PERIOD/CELLS;
    static constexpr float RANGE=12000.0f;
    struct Puff { Vector3 pos; Vector2 size; float distance; float alpha; };
    std::vector<Puff> puffs;
    Texture2D texture{};
public:
    Clouds() {
        const int n=256;
        Image img=GenImageColor(n,n,BLANK);
        for(int y=0;y<n;++y) for(int x=0;x<n;++x) {
            float dx=(x+0.5f)/n*2-1,dy=(y+0.5f)/n*2-1;
            float lumps=fbm(x/34.0f,y/34.0f,5);
            float density=smooth(0.0f,0.75f,1.0f-std::sqrt(dx*dx+dy*dy)-(1.0f-lumps)*0.55f);
            // Lit from above, greyer underneath.
            float shade=clamp01(0.94f-0.20f*dy+0.35f*(lumps-0.5f));
            unsigned char c=static_cast<unsigned char>(255*std::clamp(shade,0.70f,1.0f));
            ImageDrawPixel(&img,x,y,{c,c,static_cast<unsigned char>(std::min(255,c+6)),static_cast<unsigned char>(255*density)});
        }
        texture=LoadTextureFromImage(img);
        UnloadImage(img);
        GenTextureMipmaps(&texture);
        SetTextureFilter(texture,TEXTURE_FILTER_TRILINEAR);
    }
    ~Clouds() { UnloadTexture(texture); }
    Clouds(const Clouds&)=delete; Clouds& operator=(const Clouds&)=delete;

    void draw(const Camera3D& camera,float visibility) {
        if(visibility<0.015f) return;
        puffs.clear();
        const int reach=int(RANGE/CELL)+1;
        const int cx=int(std::floor(camera.position.x/CELL)),cz=int(std::floor(camera.position.z/CELL));
        for(int z=cz-reach;z<=cz+reach;++z) for(int x=cx-reach;x<=cx+reach;++x) {
            const int hx=x&(CELLS-1),hz=z&(CELLS-1);
            if(random01(hx,hz,0xC10Du)>0.34f) continue;
            for(int i=0;i<5;++i) {
                const uint32_t seed=0xB1u+uint32_t(i)*31u;
                const float scale=1.0f-0.11f*i;
                Vector3 pos{(x+random01(hx,hz,0xA0u))*CELL+(random01(hx,hz,seed)-0.5f)*620.0f,
                            CLOUD_ALTITUDE+(random01(hx,hz,0xE0u)-0.5f)*160.0f+(random01(hx,hz,seed+1)-0.4f)*90.0f,
                            (z+random01(hz,hx,0xA0u))*CELL+(random01(hx,hz,seed+2)-0.5f)*620.0f};
                const float distance=Vector3Distance(pos,camera.position);
                // Fade out far away, and close up so that flying through one is not a hard cut.
                const float alpha=visibility*(1.0f-smooth(RANGE*0.55f,RANGE,distance))*smooth(40,420,distance);
                if(alpha>0.01f) puffs.push_back({pos,{760.0f*scale,400.0f*scale},distance,alpha});
            }
        }
        std::sort(puffs.begin(),puffs.end(),[](const Puff& a,const Puff& b){ return a.distance>b.distance; });
        rlDrawRenderBatchActive();
        rlDisableDepthMask();
        const Rectangle all{0,0,float(texture.width),float(texture.height)};
        for(const Puff& p:puffs) DrawBillboardRec(camera,texture,all,p.pos,p.size,Fade(WHITE,p.alpha*0.85f));
        rlDrawRenderBatchActive();
        rlEnableDepthMask();
    }
};
Color hazeColor(float altitude) {
    return mixColor({172,200,222,255},{14,25,52,255},smooth(2600,5200,altitude));
}
Color skyColor(float altitude) { return mixColor({38,88,156,255},{3,7,20,255},smooth(2600,5200,altitude)); }
void drawSky(int width,int height,float altitude,float pitch,float roll,float fovy) {
    float orbit=smooth(2600,5200,altitude);
    Color top=skyColor(altitude);
    Color haze=hazeColor(altitude);
    // Keep the haze on the real horizon as the nose moves up and down.
    float pixels=height*0.5f/std::tan(fovy*DEG2RAD/2);
    int horizon=int(std::clamp(height*0.5f+std::tan(pitch)*pixels,-20000.0f,20000.0f));
    int zenith=horizon-int(pixels*1.1f);
    ClearBackground(top);
    // Tilt the horizon against the bank. The rectangles reach past the corners at any angle.
    const Vector2 middle{width*0.5f,height*0.5f};
    const int reach=width+height;
    BeginMode2D({middle,middle,-roll*RAD2DEG,1.0f});
    DrawRectangleGradientV(-reach,zenith,width+2*reach,horizon-zenith,top,haze);
    if(horizon<height+reach) DrawRectangle(-reach,horizon,width+2*reach,height+reach-horizon,haze);
    EndMode2D();
    if(orbit>0.01f) for(int i=0;i<220;++i) {
        int x=int(hash2(i,19)%uint32_t(width));
        int y=int(hash2(i,43)%uint32_t(height));
        unsigned char a=static_cast<unsigned char>((100+hash2(i,72)%130)*orbit);
        DrawPixel(x,y,{229,238,255,a});
    }
}
// The whole world with north at the top. The arrow is the ship and the pale wedge is what it can see.
void miniMap(Texture2D map,Vector3 ship,float yaw,int right,int top,int size) {
    const float left=float(right-size),y=float(top),s=float(size);
    DrawRectangle(right-size-4,top-4,size+8,size+8,{5,15,24,190});
    rlSetTexture(map.id);
    rlBegin(RL_QUADS);
    rlColor4ub(255,255,255,235);
    rlTexCoord2f(0.5f,0.5f);rlVertex2f(left,y);
    rlTexCoord2f(0.5f,-0.5f);rlVertex2f(left,y+s);
    rlTexCoord2f(-0.5f,-0.5f);rlVertex2f(left+s,y+s);
    rlTexCoord2f(-0.5f,0.5f);rlVertex2f(left+s,y);
    rlEnd();
    rlSetTexture(0);
    const Vector2 at{left+s*(0.5f-wrapCoordinate(ship.x)/TERRAIN_PERIOD),y+s*(0.5f-wrapCoordinate(ship.z)/TERRAIN_PERIOD)};
    const auto point=[&](float angle,float distance) { return Vector2{at.x+std::sin(yaw+angle)*distance,at.y-std::cos(yaw+angle)*distance}; };
    DrawTriangle(at,point(0.72f,s*0.16f),point(-0.72f,s*0.16f),{255,255,255,60});
    DrawTriangle(point(0,11),point(-2.5f,9),point(2.5f,9),{20,20,20,255});
    DrawTriangle(point(0,8),point(-2.5f,6),point(2.5f,6),{255,214,70,255});
    DrawRectangleLines(right-size-1,top-1,size+2,size+2,{143,244,219,160});
    DrawText("N",right-size/2-4,top+4,16,RAYWHITE);
}
// aim is the point on the screen that the ship is flying towards.
void hud(int screenWidth,int screenHeight,Vector3 pos,Vector2 aim,const FlightControls& flight,Texture2D map,bool help,bool boosted) {
    // Laid out for a 900-pixel-high window and scaled up on larger screens.
    const float scale=std::max(screenHeight/900.0f,1.0f);
    const int width=int(screenWidth/scale),height=int(screenHeight/scale);
    BeginMode2D({{0,0},{0,0},0.0f,scale});
    const int midX=int(aim.x/scale),midY=int(aim.y/scale);
    Color bright{143,244,219,225};
    DrawLine(midX-16,midY,midX-5,midY,bright);
    DrawLine(midX+5,midY,midX+16,midY,bright);
    DrawLine(midX,midY-15,midX,midY-6,bright);
    DrawCircleLines(midX,midY,23,{143,244,219,90});
    DrawRectangle(15,15,430,162,{5,15,24,162});
    DrawText("MOUNTAIN FLIGHT  /  JOLT + RAYLIB",27,25,20,bright);
    DrawText(TextFormat("ALTITUDE  %6.0f m",pos.y),27,55,18,RAYWHITE);
    DrawText(TextFormat("HEADING   %6.0f deg",std::fmod(std::fmod(flight.yaw*RAD2DEG,360.0f)+360.0f,360.0f)),27,77,18,RAYWHITE);
    DrawText(TextFormat("PITCH     %+6.1f deg",flight.pitch*RAD2DEG),27,99,18,RAYWHITE);
    DrawText(TextFormat("BANK      %+6.1f deg",flight.roll*RAD2DEG),27,121,18,RAYWHITE);
    DrawText(TextFormat("SPEED     %6.0f m/s",flight.speed),27,143,18,RAYWHITE);
    const int mapSize=210;
    miniMap(map,pos,flight.yaw,width-19,19,mapSize);
    if(pos.y>CLOUD_ALTITUDE+100) DrawText("ABOVE CLOUD DECK",width-215,mapSize+32,18,{212,225,248,240});
    if(boosted) DrawText("BOOST",width-95,mapSize+56,18,{254,212,102,255});
    if(help) {
        const char* lines[]={"Mouse: bank, dive and climb","Left button faster, right slower","A/D yaw    Q/E strafe    W/S thrust","V view    R reset    T upper atmosphere","F1 help    F11 window    ESC quit"};
        const int top=height-183;
        DrawRectangle(15,top,430,168,{5,15,24,150});
        DrawText("TAB  re-create the world",27,top+12,18,bright);
        for(int i=0;i<5;++i) DrawText(lines[i],27,top+37+i*25,18,RAYWHITE);
    }
    DrawText("PROCEDURAL FLIGHT PROTOTYPE",width-281,height-33,15,{210,225,233,185});
    EndMode2D();
}
// 1 in the sun and 0 in the shadow of a mountain.
float sunlightAt(const Terrain& terrain,Vector3 p) {
    float lit=1,t=10;
    for(int i=0;i<60&&lit>0;++i) {
        const Vector3 q=Vector3Add(p,Vector3Scale(SUN_DIRECTION,t));
        lit=std::min(lit,0.5f+14.0f*(q.y-terrain.heightAt(q.x,q.z))/t);
        t+=8+t*0.07f;
    }
    return clamp01(lit);
}
Atmosphere atmosphereAt(float altitude,float time) { return {SUN_DIRECTION,hazeColor(altitude),skyColor(altitude),time}; }

// Everything except the instruments. `shipAt` is where the ship is, and `air` already holds its shadow.
void drawScene(const Terrain& terrain,Planet& planet,Clouds& clouds,const ShipModel& ship,const Camera3D& camera,Vector3 shipAt,
               const ShipAxes& axes,const Atmosphere& air,float sunlight,float thrust,int width,int height) {
    const float altitude=shipAt.y,orbital=smooth(2800,4200,altitude),ground=1.0f-smooth(3400,4800,altitude);
    // The sky is painted flat, so it needs the camera's own pitch and roll.
    const Vector3 forward=Vector3Normalize(Vector3Subtract(camera.target,camera.position));
    const Vector3 right=Vector3Normalize(Vector3CrossProduct(forward,{0,1,0})),up=Vector3CrossProduct(right,forward);
    const float pitch=std::asin(std::clamp(forward.y,-1.0f,1.0f)),roll=std::atan2(Vector3DotProduct(camera.up,right),Vector3DotProduct(camera.up,up));
    drawSky(width,height,altitude,pitch,roll,camera.fovy);
    BeginMode3D(camera);
    if(orbital>0.005f) planet.draw(shipAt,orbital);
    if(ground>0.0f) terrain.draw(camera,float(width)/float(height),air,ground);
    ship.draw(camera,shipAt,axes,air,sunlight,thrust);
    Camera3D level=camera; // Cloud puffs stay level with the world when the ship banks.
    level.up={0,1,0};
    clouds.draw(level,ground);
    EndMode3D();
}
struct Start { Vector3 position; float yaw; };
// Looks for a place to start with a clear way ahead, something tall in view, and both land and sea.
Start findStart(const Terrain& terrain,uint32_t seed) {
    if(seed==0) return {{-12300,340,-1500},0.72f}; // The first world: over a tropical sea, towards a coral island and a volcano.
    Start best{{0,terrain.highestNear(0,0,400)+400,0},0.72f};
    float bestScore=-1;
    for(int i=0;i<400;++i) {
        Vector3 p{(random01(i,1,seed)-0.5f)*TERRAIN_PERIOD,0,(random01(i,2,seed)-0.5f)*TERRAIN_PERIOD*0.6f}; // Not at the poles.
        p.y=terrain.heightAt(p.x,p.z)+340;
        for(int turn=0;turn<12;++turn) {
            FlightControls flight;
            flight.yaw=(float(turn)+random01(i,3,seed))*2*PI_F/12;
            const Vector3 ahead=flight.forward();
            bool clear=true;
            for(float d=-100;d<4000&&clear;d+=100) clear=terrain.highestNear(p.x+ahead.x*d,p.z+ahead.z*d,24)<p.y+ahead.y*d-60;
            if(!clear) continue;
            float tallest=0,sea=0;
            for(int ray=-3;ray<=3;++ray) {
                flight.yaw+=float(ray)*0.14f;
                const Vector3 along=flight.forward();
                flight.yaw-=float(ray)*0.14f;
                for(float d=1500;d<11000;d+=500) {
                    const float h=terrain.heightAt(p.x+along.x*d,p.z+along.z*d);
                    tallest=std::max(tallest,(h-p.y)/d);
                    if(h<=0) sea+=1/(7*19.0f);
                }
            }
            const float score=std::min(tallest,0.22f)*5+sea*(1-sea)*4;
            if(score>bestScore) { bestScore=score;best={p,flight.yaw}; }
        }
    }
    return best;
}
// Everything that is made again for a new world.
struct World {
    Terrain terrain;
    Planet planet;
    Start start;
    FlightPhysics physics;
    explicit World(uint32_t seed) : terrain(seed),planet(terrain.map()),start(findStart(terrain,seed)),physics(terrain,start.position) {}
};
void loadingScreen(const char* text) {
    for(int i=0;i<3;++i) { // A few times, so that it also shows after the switch to full screen.
        BeginDrawing();
        ClearBackground({14,25,40,255});
        const int size=GetScreenHeight()/24;
        DrawText(text,(GetScreenWidth()-MeasureText(text,size))/2,(GetScreenHeight()-size)/2,size,{143,244,219,255});
        EndDrawing();
    }
}
} // namespace

int main() {

    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT);
    InitWindow(1440,900,"MountainFlight | raylib + Jolt Physics");
    ToggleBorderlessWindowed(); // Full screen by default. F11 switches to a normal window and back.
    DisableCursor();            // The mouse flies the ship.
    SetTargetFPS(120);
    // Essential for viewing the large orbital sphere and remote mountain range.
    rlSetClipPlanes(1.0, 30000.0);
    loadingScreen("Creating the world...");
    JPH::RegisterDefaultAllocator();
    JPH::Factory::sInstance=new JPH::Factory();
    JPH::RegisterTypes();
    try {
        {
            const double began=GetTime();
            Clouds clouds;
            ShipModel ship;
            auto world=std::make_unique<World>(0); // The first world is always the same one.
            TraceLog(LOG_INFO,"LOADING: Ready after %.1f s",GetTime()-began);
            FlightControls flight;
            ChaseCamera chase;
            const auto restart=[&] {
                world->physics.reset(world->start.position);
                flight={};
                flight.yaw=world->start.yaw;
                chase.snap(flight);
            };
            restart();
            std::random_device randomSeed;
            bool fromBridge=false;
            float sunlight=1,thrust=0;
            int settling=3; // Ignore mouse jumps while the window opens or changes size.
            bool showHelp=true;
            float accumulator=0;
            while(!WindowShouldClose()) {
                float frameTime=std::min(GetFrameTime(),0.05f);
                if(IsKeyPressed(KEY_F1)) showHelp=!showHelp;
                if(IsKeyPressed(KEY_F11)) { ToggleBorderlessWindowed();settling=3; }
                if(IsKeyPressed(KEY_V)) fromBridge=!fromBridge;
                if(IsKeyPressed(KEY_R)) restart();
                if(IsKeyPressed(KEY_TAB)&&!IsKeyDown(KEY_LEFT_ALT)&&!IsKeyDown(KEY_RIGHT_ALT)) { // Alt+Tab only switches windows.
                    loadingScreen("Creating a new world...");
                    const double before=GetTime();
                    world.reset(); // First free the old world: two of them may not fit in graphics memory.
                    world=std::make_unique<World>(randomSeed()|1u); // Never 0, the first world.
                    TraceLog(LOG_INFO,"LOADING: New world ready after %.1f s",GetTime()-before);
                    restart();
                    sunlight=1;accumulator=0;settling=3;
                }
                Terrain& terrain=world->terrain;
                FlightPhysics& physics=world->physics;
                if(IsKeyPressed(KEY_T)) { const Vector3 here=physics.position();physics.reset({here.x,5200,here.z});flight.pitch=-0.85f;flight.roll=0;flight.speed=0;chase.snap(flight); }
                const auto held=[](int a,int b){ return float(IsKeyDown(a)||IsKeyDown(b)); };
                Vector2 mouse=GetMouseDelta();
                if(!IsWindowFocused()) settling=3;
                if(settling>0) { --settling;mouse={}; }
                flight.update(mouse,IsMouseButtonDown(MOUSE_BUTTON_LEFT),IsMouseButtonDown(MOUSE_BUTTON_RIGHT),
                    held(KEY_D,KEY_RIGHT)-held(KEY_A,KEY_LEFT),float(IsKeyDown(KEY_UP))-float(IsKeyDown(KEY_DOWN)),frameTime);
                Vector3 fwd=flight.forward();
                Vector3 right=flight.levelRight();
                Vector3 desired{};
                if(IsKeyDown(KEY_W)) desired=Vector3Add(desired,fwd);
                if(IsKeyDown(KEY_S)) desired=Vector3Subtract(desired,fwd);
                if(IsKeyDown(KEY_Q)) desired=Vector3Subtract(desired,right);
                if(IsKeyDown(KEY_E)) desired=Vector3Add(desired,right);
                if(IsKeyDown(KEY_SPACE)) desired.y+=1;
                if(IsKeyDown(KEY_C)) desired.y-=1;
                bool boosted=IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT);
                if(Vector3LengthSqr(desired)>0) desired=Vector3Scale(Vector3Normalize(desired),boosted?1500.0f:245.0f);
                // The keyboard thrusters add to the speed set with the mouse.
                desired=Vector3ClampValue(Vector3Add(desired,Vector3Scale(fwd,flight.speed)),0,FlightControls::MAX_SPEED);
                accumulator=std::min(accumulator+frameTime,0.20f);
                while(accumulator>=1.0f/60.0f) { physics.step(desired);accumulator-=1.0f/60.0f; }
                Vector3 p=physics.smoothPosition(accumulator*60.0f);
                const float shipSpeed=Vector3Length(desired);
                const Vector3 top=flight.up();
                const ShipAxes axes{Vector3CrossProduct(fwd,top),top,fwd};
                Camera3D camera=chase.update(flight,p,shipSpeed,frameTime,[&](float x,float z) { return terrain.heightAt(x,z); });
                if(fromBridge) { // On the roof of the bridge, looking over the nose.
                    camera.position=Vector3Add(p,Vector3Add(Vector3Scale(fwd,8.0f),Vector3Scale(top,6.2f)));
                    camera.target=Vector3Add(camera.position,fwd);
                    camera.up=top;
                    camera.fovy=65;
                }
                sunlight+=(sunlightAt(terrain,p)-sunlight)*(1-std::exp(-6*frameTime));
                thrust+=(std::sqrt(clamp01(shipSpeed/FlightControls::MAX_SPEED))-thrust)*(1-std::exp(-3*frameTime));
                const int width=GetScreenWidth(),height=GetScreenHeight();
                Atmosphere air=atmosphereAt(p.y,float(std::fmod(GetTime(),3600.0)));
                ship.castShadow(camera,p,axes,air);
                BeginDrawing();
                drawScene(terrain,world->planet,clouds,ship,camera,p,axes,air,sunlight,thrust,width,height);
                hud(width,height,p,GetWorldToScreen(Vector3Add(p,Vector3Scale(fwd,3000)),camera),flight,terrain.map(),showHelp,boosted);
                EndDrawing();
            }
        }
    } catch(const std::exception& err) {
        std::fprintf(stderr,"Fatal error: %s\n",err.what());
        JPH::UnregisterTypes(); delete JPH::Factory::sInstance;
        JPH::Factory::sInstance=nullptr;
        CloseWindow();
        return 1;
    }
    JPH::UnregisterTypes(); delete JPH::Factory::sInstance;
    JPH::Factory::sInstance=nullptr;
    CloseWindow();
    return 0;
}
