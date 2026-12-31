#include "stdafx.h"
#undef SendInput
#undef GetForegroundWindow
#undef GetCursorInfo
#include <d3d11.h>
#include <dxgi.h>
#define XR_USE_GRAPHICS_API_D3D11
#define XR_USE_PLATFORM_WIN32
#include <unknwn.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include "MirvTime.h"
#include "WrpConsole.h"
#include "MirvVr.h"
#include "MirvVrXr.h"
#include "MirvVrGame.h"
#include "MirvVrMath.h"
#include "MirvVrSettings.h"
#include "MirvVrBody.h"
#include "MirvVrProps.h"
#include "MirvVrShots.h"
bool g_bInOwnDraw = false;
#include "../deps/release/prop/cs2/sdk_src/public/cdll_int.h"
#include <map>
#include <set>
#include <string>
#include <vector>
#include <deque>
#include <stdarg.h>
static int g_fail = 0;
#define EXPECT(c, ...) do { if (!(c)) { g_fail++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); fflush(stdout);} } while (0)
static bool g_quiet = false;
static std::string g_log;
static void P(const char * f, ...) { char b[4096]; va_list a; va_start(a,f); vsnprintf(b,sizeof b,f,a); va_end(a); g_log += b; if (!g_quiet) { fputs(b, stdout); fflush(stdout);} }
namespace advancedfx { Con_Printf_t Message = P, Warning = P; }
int g_AfxVrFrameIndex = 0, g_AfxVrPassIndex = 0;
ID3D11Device * g_pDevice; IDXGISwapChain * g_pSwapChain; ID3D11DeviceContext * ctx; HWND wnd;
static std::map<std::string, void(*)(advancedfx::ICommandArgs*)> & Cmds() { static std::map<std::string, void(*)(advancedfx::ICommandArgs*)> m; return m; }
MockCmd::MockCmd(const char * n, void(*f)(advancedfx::ICommandArgs*)) { Cmds()[n] = f; }
struct Args : advancedfx::ICommandArgs { std::vector<std::string> a; int ArgC() override { return a.size(); } const char * ArgV(int i) override { return a[i].c_str(); } };
static void Con(const std::string & line) { Args a; size_t p=0; while (p<line.size()) { size_t e=line.find(' ',p); if (e==std::string::npos) e=line.size(); if (e>p) a.a.push_back(line.substr(p,e-p)); p=e+1; } auto i=Cmds().find(a.a[0]); if (i!=Cmds().end()) i->second(&a); }
static std::vector<std::string> g_sent;
static std::string g_level;
struct Eng : SOURCESDK::CS2::ISource2EngineToClient { void ExecuteClientCmd(int,const char*c,bool) override { g_sent.push_back(c); P("  > %s\n", c); } const char*GetLevelNameShort() override { return g_level.c_str(); } bool IsPlayingDemo() override { return false; } } eng;
SOURCESDK::CS2::ISource2EngineToClient * g_pEngineToClient = &eng;
CMirvTime g_MirvTime; bool CMirvTime::GetCurrentDemoTick(int&){return false;} float CMirvTime::interval_per_tick_get(){return 1/64.f;}
// what CS2's own shots are told: test-shots.cpp has the catching of them
static MirvVrShots::Now g_shotsTold; static MirvVrShots::State g_shotsState;
namespace MirvVrShots { void Tell(const Now & n) { g_shotsTold = n; if (n.wanted && kIdle == g_shotsState) g_shotsState = kLooking; } State Get() { return g_shotsState; } unsigned Moved() { return 0; } }
// ---- the pretend game
static AfxVrGameFacts facts;
// g_own: the match runs in this CS2. Its server's number of rounds is the true one, and the player's side is behind.
static bool g_own; static int g_ownClip, g_behind, g_thrown;
void AfxVr_ReadGameFacts(AfxVrGameFacts & f) { if (g_own && facts.clip != g_ownClip && ++g_behind > 4) { facts.clip = g_ownClip; g_behind = 0; } facts.ownClip = g_own ? g_ownClip : -1; f = facts; }
bool AfxVr_ThrowRounds(const AfxVrGameFacts & f, int n) { if (!g_own || n <= 0 || g_ownClip < n || facts.reloading) return false; g_ownClip -= n; g_thrown += n; return true; }
void AfxVr_ReadGameOffsets() {}
void AfxVr_SayWhatIsMissing() {}
static std::vector<AfxVrHud::Player> players; void AfxVr_ReadPlayers(std::vector<AfxVrHud::Player> & p) { p = players; }
static float g_infinite; float AfxVr_ReadNumber(const char * n, float, float, float d) { return strcmp(n,"sv_infinite_ammo") ? d : g_infinite; }
static AfxVrScene::Marks marks; static bool g_noRoom; static std::string g_room="de_mirage_vanity";
std::string AfxVr_MenuRoom() { return g_room; } bool AfxVr_HaveMap(const std::string & m) { return !g_noRoom; } std::string AfxVr_ModelFolder() { return std::string(); } void AfxVr_FindMarks(AfxVrScene::Marks & m) { m = marks; }
// CS2's scenes with characters in them, and its own camera looking at them, which never keeps still
static AfxVrStage::Seen g_show; static bool g_coming, g_comingKnown = true, g_film; static float g_filmAt[3];
void AfxVr_FindStage(AfxVrStage::Seen & o) { o = g_show; o.intro = g_coming; o.rulesKnown = g_comingKnown; } bool AfxVr_TeamsComingOn(bool & known) { known = g_comingKnown; return known && g_coming; }
static bool g_armsGone, g_gunGone, g_inStep; static float g_eyeZ = 64; static float camYaw = 40, camPitch = 0, kickPitch = 0; static std::deque<std::pair<int,int>> flight;
static int leftDown, leftUp, rightDown, rightUp, wheel; static std::vector<std::pair<int,bool>> keys; static bool cursorShowing;
UINT MockSendInput(UINT n, LPINPUT in, int) { int dx=0,dy=0; for (UINT i=0;i<n;i++) { if (in[i].type==INPUT_MOUSE) { DWORD f=in[i].mi.dwFlags; if ((f&MOUSEEVENTF_MOVE)&&!(f&MOUSEEVENTF_ABSOLUTE)) { dx+=in[i].mi.dx; dy+=in[i].mi.dy; } if (f&MOUSEEVENTF_LEFTDOWN) leftDown++; if (f&MOUSEEVENTF_LEFTUP) leftUp++; if (f&MOUSEEVENTF_RIGHTDOWN) rightDown++; if (f&MOUSEEVENTF_RIGHTUP) rightUp++; if (f&MOUSEEVENTF_WHEEL) wheel += (int)in[i].mi.mouseData; } else keys.push_back({in[i].ki.wVk?in[i].ki.wVk:-(int)in[i].ki.wScan, !(in[i].ki.dwFlags&KEYEVENTF_KEYUP)}); }
 if (flight.empty()) flight.push_back({0,0}); flight.back().first+=dx; flight.back().second+=dy; return n; }
static bool g_front = true;
HWND MockForeground() { return g_front ? wnd : NULL; }
BOOL MockCursorInfo(PCURSORINFO p) { p->flags = cursorShowing ? CURSOR_SHOWING : 0; return TRUE; }
static int g_eyeNow; static bool GameDepth(AfxVrGameDepth & out); bool AfxVr_GetGameDepth(AfxVrGameDepth & out) { return GameDepth(out); }
// ---- the pretend runtime
static double T = 1.0; static const double DT = 1.0/90;
struct Pose { float yaw, pitch; float x,y,z; };
static Pose head = {0,0,0,1.6f,0}, hand[2] = {{0,0,-.2f,1.3f,-.3f},{0,0,.2f,1.3f,-.3f}};
static XrQuaternionf Q(float yaw, float pitch) { float y=yaw*(float)M_PI/360, p=pitch*(float)M_PI/360; return { cosf(y)*sinf(p), sinf(y)*cosf(p), -sinf(y)*sinf(p), cosf(y)*cosf(p) }; }
static bool g_wrung; static XrQuaternionf g_leftTurn;                    // the left hand turned some other way
static XrPosef PP(const Pose & p) { return { Q(p.yaw,p.pitch), {p.x,p.y,p.z} }; }
struct Act { XrActionType type; std::string name; std::vector<XrPath> subs; };
struct SC { int w,h; std::vector<ID3D11Texture2D*> img; int next=0; int acquired=-1; bool waited=false; int released=-1; };
struct Sp { int kind; XrAction a; int hand; };
static std::vector<std::string> paths(1); static std::map<uint64_t,Act> acts; static std::set<std::string> localized; static std::map<uint64_t,SC> scs; static std::map<uint64_t,Sp> spaces;
static std::map<uint64_t,std::set<std::string>> bound; // action -> index binding paths
static uint64_t nextH = 100; static int haptics; static int waits, begins, ends; static bool focused;
static std::deque<XrSessionState> states;
static std::map<std::string,float> val; // input path -> value
static std::map<std::string,std::pair<float,float>> val2;
template<class H> static uint64_t U(H h) { return (uint64_t)h; }
static const char * S(XrPath p) { return p<paths.size()?paths[p].c_str():"?"; }
static int g_instances, g_led; static const bool g_wine = nullptr != GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_version");
static const bool g_quest = nullptr != getenv("QUEST");
static std::string g_with = "index";   // the controllers in the pretend player's hands
#define F(ret,name) static ret XRAPI_CALL name
F(XrResult,xrCreateInstance_m)(const XrInstanceCreateInfo*c, XrInstance*i){ EXPECT(c->type==XR_TYPE_INSTANCE_CREATE_INFO,"type"); for(uint32_t k=0;k<c->enabledExtensionCount;k++) printf("ext %s\n",c->enabledExtensionNames[k]); *i=(XrInstance)1; g_instances++; return XR_SUCCESS; }
F(XrResult,xrEnumerateInstanceExtensionProperties_m)(const char*,uint32_t cap,uint32_t*n,XrExtensionProperties*p){ static const char*const e[]={XR_KHR_D3D11_ENABLE_EXTENSION_NAME,XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME,XR_EXT_SAMSUNG_ODYSSEY_CONTROLLER_EXTENSION_NAME,XR_EXT_HP_MIXED_REALITY_CONTROLLER_EXTENSION_NAME,XR_BD_CONTROLLER_INTERACTION_EXTENSION_NAME}; *n=5; if(cap) for(int i=0;i<5;i++) strcpy(p[i].extensionName,e[i]); return XR_SUCCESS; }
F(XrResult,ok1)(void*){return XR_SUCCESS;}
// Which VR program answers, with the real OpenXR loader in between (LinkRun). Without that it is SteamVR.
static char g_rt='s';static bool g_link,g_has[128];static std::string g_askedOf;
extern "C" __declspec(dllexport) void StandInRuntime(const char*file){g_rt=strstr(file,"steamxr")?'s':strstr(file,"virtual")?'v':'m';g_askedOf+=g_rt;}
// trouble: SteamVR gone, no room for the pictures, a controller switched off
static bool g_lost, g_failing, g_pollLost, g_refuse, g_idle, g_noPictures, g_leftOff, g_rightOff; static int g_asked;
F(XrResult,xrDestroyInstance_m)(XrInstance){ acts.clear(); bound.clear(); localized.clear(); g_instances--; return XR_SUCCESS; }
F(XrResult,xrDestroySpace_m)(XrSpace s){ EXPECT(spaces.erase(U(s)),"destroy space"); return XR_SUCCESS; }
F(XrResult,xrGetInstanceProperties_m)(XrInstance,XrInstanceProperties*p){ strcpy(p->runtimeName,g_rt=='m'?"Oculus":g_rt=='v'?"VirtualDesktopXR":"SteamVR/OpenXR"); p->runtimeVersion=XR_MAKE_VERSION(2,1,0); return XR_SUCCESS; }
F(XrResult,xrGetSystem_m)(XrInstance,const XrSystemGetInfo*,XrSystemId*s){if(g_link&&!g_has[(int)g_rt])return XR_ERROR_FORM_FACTOR_UNAVAILABLE;*s=7;return XR_SUCCESS;}
F(XrResult,xrGetSystemProperties_m)(XrInstance,XrSystemId,XrSystemProperties*p){strcpy(p->systemName,"mock index");p->graphicsProperties={4096,4096,16};return XR_SUCCESS;}
F(XrResult,xrEnumerateViewConfigurationViews_m)(XrInstance,XrSystemId,XrViewConfigurationType,uint32_t c,uint32_t*n,XrViewConfigurationView*v){*n=2;if(c)for(int i=0;i<2;i++){v[i].recommendedImageRectWidth=2016;v[i].recommendedImageRectHeight=2240;}return XR_SUCCESS;}
F(XrResult,xrGetViewConfigurationProperties_m)(XrInstance,XrSystemId,XrViewConfigurationType,XrViewConfigurationProperties*p){p->fovMutable=XR_TRUE;return XR_SUCCESS;}
F(XrResult,xrResultToString_m)(XrInstance,XrResult r,char b[64]){sprintf(b,"R%d",r);return XR_SUCCESS;}
F(XrResult,xrPollEvent_m)(XrInstance,XrEventDataBuffer*e){ if(g_pollLost)return XR_ERROR_INSTANCE_LOST; if(states.empty())return XR_EVENT_UNAVAILABLE; auto*s=(XrEventDataSessionStateChanged*)e; *s={XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED}; s->state=states.front(); states.pop_front(); focused=s->state==XR_SESSION_STATE_FOCUSED; return XR_SUCCESS;}
F(XrResult,xrCreateSession_m)(XrInstance,const XrSessionCreateInfo*,XrSession*s){*s=(XrSession)5; states={XR_SESSION_STATE_IDLE,XR_SESSION_STATE_READY};if(g_idle)states.pop_back(); return XR_SUCCESS;}
F(XrResult,xrDestroySession_m)(XrSession){ return XR_SUCCESS;}
F(XrResult,xrBeginSession_m)(XrSession,const XrSessionBeginInfo*){ waits=begins=ends=0; states.push_back(XR_SESSION_STATE_SYNCHRONIZED);states.push_back(XR_SESSION_STATE_VISIBLE);states.push_back(XR_SESSION_STATE_FOCUSED); return XR_SUCCESS;}
F(XrResult,xrCreateReferenceSpace_m)(XrSession,const XrReferenceSpaceCreateInfo*,XrSpace*s){spaces[++nextH]={0,0,0};*s=(XrSpace)nextH;return XR_SUCCESS;}
F(XrResult,xrEnumerateSwapchainFormats_m)(XrSession,uint32_t c,uint32_t*n,int64_t*f){*n=3;if(c){f[0]=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;f[1]=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;f[2]=DXGI_FORMAT_R8G8B8A8_UNORM;}return XR_SUCCESS;}
F(XrResult,xrCreateSwapchain_m)(XrSession,const XrSwapchainCreateInfo*c,XrSwapchain*s){g_asked++;if(g_noPictures&&scs.size()>=2)return XR_ERROR_RUNTIME_FAILURE;SC x;x.w=c->width;x.h=c->height;for(int i=0;i<3;i++){D3D11_TEXTURE2D_DESC d={};d.Width=c->width;d.Height=c->height;d.MipLevels=1;d.ArraySize=1;d.Format=(DXGI_FORMAT)c->format;d.SampleDesc.Count=1;d.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;ID3D11Texture2D*t=0;HRESULT h=g_pDevice->CreateTexture2D(&d,0,&t);EXPECT(SUCCEEDED(h),"swapchain tex %dx%d fmt %d",x.w,x.h,(int)c->format);x.img.push_back(t);}scs[++nextH]=x;*s=(XrSwapchain)nextH;printf("swapchain %dx%d fmt %d = %d\n",x.w,x.h,(int)c->format,(int)nextH);return XR_SUCCESS;}
F(XrResult,xrDestroySwapchain_m)(XrSwapchain s){scs.erase(U(s));return XR_SUCCESS;}
F(XrResult,xrEnumerateSwapchainImages_m)(XrSwapchain s,uint32_t c,uint32_t*n,XrSwapchainImageBaseHeader*b){*n=3;if(c)for(int i=0;i<3;i++)((XrSwapchainImageD3D11KHR*)b)[i].texture=scs[U(s)].img[i];return XR_SUCCESS;}
F(XrResult,xrAcquireSwapchainImage_m)(XrSwapchain s,const XrSwapchainImageAcquireInfo*,uint32_t*i){auto it=scs.find(U(s));if(it==scs.end()){EXPECT(0,"acquire dead swapchain");return XR_ERROR_HANDLE_INVALID;}SC&x=it->second;EXPECT(x.acquired<0,"acquired twice");x.acquired=x.next;x.next=(x.next+1)%3;x.waited=false;*i=x.acquired;return XR_SUCCESS;}
F(XrResult,xrWaitSwapchainImage_m)(XrSwapchain s,const XrSwapchainImageWaitInfo*){SC&x=scs[U(s)];EXPECT(x.acquired>=0&&!x.waited,"wait order");x.waited=true;return XR_SUCCESS;}
F(XrResult,xrReleaseSwapchainImage_m)(XrSwapchain s,const XrSwapchainImageReleaseInfo*){SC&x=scs[U(s)];EXPECT(x.waited,"release order");x.released=x.acquired;x.acquired=-1;x.waited=false;return XR_SUCCESS;}
F(XrResult,xrWaitFrame_m)(XrSession,const XrFrameWaitInfo*,XrFrameState*f){if(g_lost)return XR_ERROR_SESSION_LOST;if(g_failing)return XR_ERROR_RUNTIME_FAILURE;EXPECT(waits==begins,"wait %d begin %d",waits,begins);waits++;T+=DT;f->predictedDisplayTime=(XrTime)(T*1e9);f->predictedDisplayPeriod=(XrDuration)(DT*1e9);f->shouldRender=XR_TRUE;return XR_SUCCESS;}
F(XrResult,xrBeginFrame_m)(XrSession,const XrFrameBeginInfo*){begins++;EXPECT(waits==begins,"begin w/o wait");EXPECT(begins==ends+1,"begin while open %d %d",begins,ends);return XR_SUCCESS;}
struct Lay { int kind; XrPosef pose; float w,h; int sw; XrRect2Di r; XrFovf fov[2]; XrPosef eye[2]; int sc; };
static std::vector<Lay> last;
static void CheckSub(const XrSwapchainSubImage & s){auto it=scs.find(U(s.swapchain));if(it==scs.end()){EXPECT(0,"dead swapchain in layer");return;}EXPECT(it->second.released>=0,"never released %dx%d",it->second.w,it->second.h);auto&r=s.imageRect;EXPECT(r.offset.x>=0&&r.offset.y>=0&&r.extent.width>0&&r.extent.height>0&&r.offset.x+r.extent.width<=it->second.w&&r.offset.y+r.extent.height<=it->second.h,"rect %d %d %d %d in %d %d",r.offset.x,r.offset.y,r.extent.width,r.extent.height,it->second.w,it->second.h);EXPECT(s.imageArrayIndex==0,"array");}
static void CheckQ(const XrQuaternionf&q){float n=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;EXPECT(fabsf(n-1)<0.01f,"quat %f",n);}
F(XrResult,xrEndFrame_m)(XrSession,const XrFrameEndInfo*e){ends++;if(g_refuse)return XR_ERROR_RUNTIME_FAILURE;EXPECT(ends==begins,"end w/o begin");EXPECT(e->displayTime>0,"time");EXPECT(e->layerCount<=16,"layers %u",e->layerCount);last.clear();uint32_t from=0;/* on Linux a quad too small to see goes in front of the world, for Proton */if(g_wine&&e->layerCount>1&&(e->layers[0]->type==XR_TYPE_COMPOSITION_LAYER_PROJECTION||e->layers[1]->type==XR_TYPE_COMPOSITION_LAYER_PROJECTION)){auto*q=(const XrCompositionLayerQuad*)e->layers[0];EXPECT(q->type==XR_TYPE_COMPOSITION_LAYER_QUAD&&q->size.width<=.001f,"nothing in front of the world");if(q->type==XR_TYPE_COMPOSITION_LAYER_QUAD){CheckSub(q->subImage);from=1;g_led++;}}
 for(uint32_t i=from;i<e->layerCount;i++){auto*l=e->layers[i];if(l->type==XR_TYPE_COMPOSITION_LAYER_PROJECTION){auto*p=(const XrCompositionLayerProjection*)l;Lay x={0};EXPECT(p->viewCount==2,"views");for(int k=0;k<2;k++){CheckSub(p->views[k].subImage);CheckQ(p->views[k].pose.orientation);x.fov[k]=p->views[k].fov;x.eye[k]=p->views[k].pose;}EXPECT(spaces.count(U(p->space)),"space");last.push_back(x);}else if(l->type==XR_TYPE_COMPOSITION_LAYER_QUAD){auto*q=(const XrCompositionLayerQuad*)l;Lay x={1};CheckSub(q->subImage);CheckQ(q->pose.orientation);EXPECT(q->size.width>0&&q->size.height>0&&q->size.width<100,"size %f %f",q->size.width,q->size.height);EXPECT(spaces.count(U(q->space)),"space");x.pose=q->pose;x.w=q->size.width;x.h=q->size.height;x.sw=scs[U(q->subImage.swapchain)].w;x.r=q->subImage.imageRect;x.sc=(int)U(q->subImage.swapchain);last.push_back(x);}else EXPECT(0,"layer type");}return XR_SUCCESS;}
F(XrResult,xrLocateViews_m)(XrSession,const XrViewLocateInfo*,XrViewState*s,uint32_t,uint32_t*n,XrView*v){*n=2;s->viewStateFlags=XR_VIEW_STATE_POSITION_VALID_BIT|XR_VIEW_STATE_ORIENTATION_VALID_BIT;for(int e=0;e<2;e++){float side=e?1.f:-1.f;/* eyes canted 5 degrees outwards, like an Index */ XrQuaternionf q=Q(head.yaw,head.pitch);XrQuaternionf c=Q(-side*5,0);XrQuaternionf r={q.w*c.x+q.x*c.w+q.y*c.z-q.z*c.y,q.w*c.y-q.x*c.z+q.y*c.w+q.z*c.x,q.w*c.z+q.x*c.y-q.y*c.x+q.z*c.w,q.w*c.w-q.x*c.x-q.y*c.y-q.z*c.z};v[e].pose.orientation=r;float d[3];AfxVrMath::QuatRotate(q.x,q.y,q.z,q.w,side*.032f,0,0,d[0],d[1],d[2]);v[e].pose.position={head.x+d[0],head.y+d[1],head.z+d[2]};float in=45.f*M_PI/180,out=50.f*M_PI/180;v[e].fov={e?-in:-out,e?out:in,.9f,-.9f};if(g_quest){/* flat eyes, that see further down than up */v[e].pose.orientation=q;in=40.f*M_PI/180;out=54.f*M_PI/180;v[e].fov={e?-in:-out,e?out:in,.77f,-.96f};}}return XR_SUCCESS;}
F(XrResult,xrStringToPath_m)(XrInstance,const char*s,XrPath*p){for(size_t i=1;i<paths.size();i++)if(paths[i]==s){*p=i;return XR_SUCCESS;}paths.push_back(s);*p=paths.size()-1;return XR_SUCCESS;}
F(XrResult,xrCreateActionSet_m)(XrInstance,const XrActionSetCreateInfo*,XrActionSet*s){*s=(XrActionSet)9;return XR_SUCCESS;}
F(XrResult,xrCreateAction_m)(XrActionSet,const XrActionCreateInfo*c,XrAction*a){Act x{c->actionType,c->actionName};for(char ch:x.name)EXPECT((ch>='a'&&ch<='z')||(ch>='0'&&ch<='9')||ch=='-'||ch=='_'||ch=='.',"action name %s",c->actionName);EXPECT(localized.insert(c->localizedActionName).second,"dup %s",c->localizedActionName);for(auto&k:acts)EXPECT(k.second.name!=x.name,"dup name %s",c->actionName);for(uint32_t i=0;i<c->countSubactionPaths;i++)x.subs.push_back(c->subactionPaths[i]);acts[++nextH]=x;*a=(XrAction)nextH;return XR_SUCCESS;}
F(XrResult,xrSuggestInteractionProfileBindings_m)(XrInstance,const XrInteractionProfileSuggestedBinding*s){std::string p=S(s->interactionProfile);printf("profile %s, %u bindings\n",p.c_str(),s->countSuggestedBindings);
 static const std::set<std::string> idx={"system/click","system/touch","a/click","a/touch","b/click","b/touch","squeeze/value","squeeze/force","trigger/click","trigger/value","trigger/touch","thumbstick","thumbstick/x","thumbstick/y","thumbstick/click","thumbstick/touch","trackpad","trackpad/x","trackpad/y","trackpad/force","trackpad/touch","grip/pose","aim/pose"};
 static const std::set<std::string> tl={"x/click","y/click","x/touch","y/touch","menu/click"},tr={"a/click","b/click","a/touch","b/touch"},tb={"squeeze/value","trigger/value","trigger/touch","thumbstick/touch","thumbrest/touch","thumbstick","thumbstick/click","grip/pose","aim/pose"};
 for(uint32_t i=0;i<s->countSuggestedBindings;i++){std::string b=S(s->suggestedBindings[i].binding);EXPECT(acts.count(U(s->suggestedBindings[i].action)),"unknown action");bool left=b.find("/user/hand/left/")==0;std::string r=b.substr(left?16:17);Act&a=acts[U(s->suggestedBindings[i].action)];if(r=="output/haptic"){EXPECT(a.type==XR_ACTION_TYPE_VIBRATION_OUTPUT,"haptic type");continue;}EXPECT(r.find("input/")==0,"path %s",b.c_str());r=r.substr(6);bool good=p.find("index")!=std::string::npos?idx.count(r):p.find("oculus")!=std::string::npos?(tb.count(r)||(left?tl:tr).count(r)):/* test-controls has the others */true;EXPECT(good,"unsupported %s %s",p.c_str(),b.c_str());bool isPose=r.find("pose")!=std::string::npos;EXPECT(isPose==(a.type==XR_ACTION_TYPE_POSE_INPUT),"pose type %s",b.c_str());bool isV2=r=="thumbstick"||r=="trackpad";EXPECT(isV2==(a.type==XR_ACTION_TYPE_VECTOR2F_INPUT),"vec type %s",b.c_str());if(p.find(g_with)!=std::string::npos)bound[U(s->suggestedBindings[i].action)].insert(b);}return XR_SUCCESS;}
F(XrResult,xrAttachSessionActionSets_m)(XrSession,const XrSessionActionSetsAttachInfo*){return XR_SUCCESS;}
F(XrResult,xrSyncActions_m)(XrSession,const XrActionsSyncInfo*){return focused?XR_SUCCESS:XR_SESSION_NOT_FOCUSED;}
static bool Find(const XrActionStateGetInfo*g,std::string&out){auto it=acts.find(U(g->action));if(it==acts.end()){EXPECT(0,"state of unknown action");return false;}if(g->subactionPath){bool has=false;for(auto s:it->second.subs)has|=s==g->subactionPath;EXPECT(has,"subpath not declared for %s",it->second.name.c_str());}for(auto&b:bound[U(g->action)])if(!g->subactionPath||b.find(S(g->subactionPath))==0){out=b;return true;}return false;}
F(XrResult,xrGetActionStateFloat_m)(XrSession,const XrActionStateGetInfo*g,XrActionStateFloat*s){EXPECT(acts[U(g->action)].type==XR_ACTION_TYPE_FLOAT_INPUT,"float type");std::string b;s->isActive=Find(g,b);s->currentState=s->isActive?val[b]:0;return XR_SUCCESS;}
F(XrResult,xrGetActionStateBoolean_m)(XrSession,const XrActionStateGetInfo*g,XrActionStateBoolean*s){EXPECT(acts[U(g->action)].type==XR_ACTION_TYPE_BOOLEAN_INPUT,"bool type %s",acts[U(g->action)].name.c_str());std::string b;s->isActive=Find(g,b);s->currentState=s->isActive&&val.count(b)&&val[b]>.5f;
 /* a finger rests on its button unless it is said to be off it: one of several is enough */
 if(b.size()>6&&!b.compare(b.size()-6,6,"/touch")){s->currentState=XR_FALSE;for(auto&k:bound[U(g->action)])if(!g->subactionPath||k.find(S(g->subactionPath))==0){auto v=val.find(k);if(v==val.end()||v->second>.5f)s->currentState=XR_TRUE;}}
 return XR_SUCCESS;}
F(XrResult,xrGetActionStateVector2f_m)(XrSession,const XrActionStateGetInfo*g,XrActionStateVector2f*s){EXPECT(acts[U(g->action)].type==XR_ACTION_TYPE_VECTOR2F_INPUT,"vec type");std::string b;s->isActive=Find(g,b);if(s->isActive){s->currentState.x=val2[b].first;s->currentState.y=val2[b].second;}return XR_SUCCESS;}
F(XrResult,xrGetActionStatePose_m)(XrSession,const XrActionStateGetInfo*,XrActionStatePose*s){s->isActive=XR_TRUE;return XR_SUCCESS;}
F(XrResult,xrApplyHapticFeedback_m)(XrSession,const XrHapticActionInfo*h,const XrHapticBaseHeader*b){EXPECT(acts[U(h->action)].type==XR_ACTION_TYPE_VIBRATION_OUTPUT,"buzz type");auto*v=(const XrHapticVibration*)b;EXPECT(v->amplitude>=0&&v->amplitude<=1,"amp");haptics++;return XR_SUCCESS;}
F(XrResult,xrCreateActionSpace_m)(XrSession,const XrActionSpaceCreateInfo*c,XrSpace*s){spaces[++nextH]={1,c->action,strstr(S(c->subactionPath),"right")?1:0};EXPECT(acts[U(c->action)].type==XR_ACTION_TYPE_POSE_INPUT,"space type");*s=(XrSpace)nextH;return XR_SUCCESS;}
F(XrResult,xrLocateSpace_m)(XrSpace s,XrSpace b,XrTime t,XrSpaceLocation*l){auto it=spaces.find(U(s));if(it==spaces.end()||!spaces.count(U(b))){EXPECT(0,"locate dead space");return XR_ERROR_HANDLE_INVALID;}l->locationFlags=it->second.kind==1&&(it->second.hand==0?g_leftOff:g_rightOff)?3:15;l->pose=PP(hand[it->second.hand]);if(it->second.kind==1&&it->second.hand==0&&g_wrung)l->pose.orientation=g_leftTurn;
 // The handle stands 76 degrees up from where the controller points, which is how a gun's grip lies to its barrel: so here a gun points where the controller does.
 if(it->second.kind==1&&acts[U(it->second.a)].name=="hand"){const float h=76*(float)M_PI/360;const XrQuaternionf q=l->pose.orientation,x={sinf(h),0,0,cosf(h)};l->pose.orientation={q.w*x.x+q.x*x.w,q.y*x.w+q.z*x.x,q.z*x.w-q.y*x.x,q.w*x.w-q.x*x.x};}
 return XR_SUCCESS;}
F(XrResult,xrGetD3D11GraphicsRequirementsKHR_m)(XrInstance,XrSystemId,XrGraphicsRequirementsD3D11KHR*r){r->minFeatureLevel=D3D_FEATURE_LEVEL_11_0;return XR_SUCCESS;}
static float rate=120,askedRate; 
F(XrResult,xrEnumerateDisplayRefreshRatesFB_m)(XrSession,uint32_t c,uint32_t*n,float*f){*n=4;if(c){f[0]=80;f[1]=90;f[2]=120;f[3]=144;}return XR_SUCCESS;}
F(XrResult,xrGetDisplayRefreshRateFB_m)(XrSession,float*f){*f=rate;return XR_SUCCESS;}
F(XrResult,xrRequestDisplayRefreshRateFB_m)(XrSession,float f){askedRate=rate=f;return XR_SUCCESS;}
extern "C" XrResult XRAPI_CALL Gipa(XrInstance,const char*n,PFN_xrVoidFunction*f){
#define G(x) if(!strcmp(n,#x)){*f=(PFN_xrVoidFunction)x##_m;return XR_SUCCESS;}
G(xrCreateInstance)G(xrEnumerateInstanceExtensionProperties)G(xrGetInstanceProperties)G(xrGetSystem)G(xrGetSystemProperties)G(xrEnumerateViewConfigurationViews)G(xrGetViewConfigurationProperties)G(xrResultToString)G(xrPollEvent)G(xrCreateSession)G(xrDestroySession)G(xrBeginSession)G(xrCreateReferenceSpace)G(xrDestroySpace)G(xrEnumerateSwapchainFormats)G(xrCreateSwapchain)G(xrDestroySwapchain)G(xrEnumerateSwapchainImages)G(xrAcquireSwapchainImage)G(xrWaitSwapchainImage)G(xrReleaseSwapchainImage)G(xrWaitFrame)G(xrBeginFrame)G(xrEndFrame)G(xrLocateViews)G(xrStringToPath)G(xrCreateActionSet)G(xrCreateAction)G(xrSuggestInteractionProfileBindings)G(xrAttachSessionActionSets)G(xrSyncActions)G(xrGetActionStateFloat)G(xrGetActionStateBoolean)G(xrGetActionStateVector2f)G(xrGetActionStatePose)G(xrApplyHapticFeedback)G(xrCreateActionSpace)G(xrLocateSpace)G(xrGetD3D11GraphicsRequirementsKHR)G(xrEnumerateDisplayRefreshRatesFB)G(xrGetDisplayRefreshRateFB)G(xrRequestDisplayRefreshRateFB)
G(xrDestroyInstance)
if(!strcmp(n,"xrEndSession")||!strcmp(n,"xrDestroyActionSet")){*f=(PFN_xrVoidFunction)ok1;return XR_SUCCESS;}
printf("no %s\n",n);*f=0;return XR_ERROR_FUNCTION_UNSUPPORTED;}
extern "C" __declspec(dllexport) XrResult XRAPI_CALL xrGetInstanceProcAddr(XrInstance i,const char*n,PFN_xrVoidFunction*f){return Gipa(i,n,f);}
// ---- a frame of the game
static float g_hitYaw,g_hitPitch; static float zoomFov=40; static unsigned char view[0x600]; static ID3D11Texture2D * target; static float applied[3][7]; static float vmOff[3], vmFov; static float onceAngles[3];
static float g_noCamera;   // a CS2 update has moved the camera, and this is what is read instead
static void Frame() {
  MirvVrXr_EngineThread_Frame(); g_AfxVrFrameIndex++;
  if (flight.empty()) flight.push_back({0,0});
  // counts land two frames late
  flight.push_back({0,0});
  while (flight.size() > 3) { auto c = flight.front(); flight.pop_front(); camYaw = AfxVrMath::NormalizeDegrees(camYaw - c.first*0.022f*1.25f*(facts.scoped?zoomFov/90:1)); camPitch += c.second*0.022f*1.25f*(facts.scoped?zoomFov/90:1); if (camPitch>89) camPitch=89; if (camPitch<-89) camPitch=-89; }
  if(g_AfxVrHidden.armsId&&!g_armsGone)g_AfxVrHidden.arms++;
  if(g_AfxVrHidden.gun&&!g_gunGone)g_AfxVrHidden.guns++;
  float * o=(float*)(view+0x4a0), * a=(float*)(view+0x4b8), * f=(float*)(view+0x498);
  AfxVr_BeforeViewSetupRead(view);
  float ox=100,oy=200,oz=g_eyeZ, ax=camPitch+kickPitch, ay=camYaw, az=0, fov=facts.scoped?zoomFov:90.f; if(g_noCamera){ox=ax=ay=g_noCamera;fov=0;} if(g_film){static float t=0;t+=.02f;ox=g_filmAt[0]+12*sinf(t);oy=g_filmAt[1]+12*cosf(t);oz=g_filmAt[2];}
  AfxVr_AfterViewSetup(view, ox,oy,oz,ax,ay,az,fov); o[0]=ox;o[1]=oy;o[2]=oz;a[0]=ax;a[1]=ay;a[2]=az;f[0]=fov;f[1]=68; onceAngles[0]=ax;onceAngles[1]=ay;onceAngles[2]=az;
  vmOff[0]=2;vmOff[1]=2;vmOff[2]=-2;vmFov=68; AfxVr_OverrideViewmodel(vmOff,&vmFov); f[1]=vmFov;
  bool passes=MirvVrXr_WantsPasses(); int n=passes?3:1; unsigned long long t=MirvVrXr_EngineThread_FrameTicket();
  // engine widens the field for the window
  float aspect=2016.f/2240; f[0]=2*atanf(tanf(f[0]*M_PI/360)*aspect/(4/3.f))*360/(2*M_PI);
  for(int p=0;p<n;p++){ AfxVr_OnBeginRenderPass(p); for(int k=0;k<3;k++){applied[p][k]=o[k];applied[p][3+k]=a[k];} applied[p][6]=f[0];
    if(p==0){ if(MirvVrXr_WantsPanelClear()) MirvVrXr_RenderThread_ClearForPanel(ctx,target,t); if(MirvVrXr_WantsPanel()) MirvVrXr_RenderThread_SubmitPanel(ctx,target,t); }
    else { g_eyeNow=p-1; MirvVrXr_RenderThread_SubmitEye(p-1,ctx,target,t); } }
  if(g_inStep){/* without a graphics card the pictures pile up faster than they are drawn */static ID3D11Query*q;if(!q){D3D11_QUERY_DESC d={D3D11_QUERY_EVENT,0};g_pDevice->CreateQuery(&d,&q);}ctx->End(q);ctx->Flush();while(ctx->GetData(q,0,0,0)==S_FALSE)Sleep(1);}
  Sleep(1);
}
static void Frames(int n){for(int i=0;i<n;i++)Frame();}
static void Wait(int ms){DWORD t=GetTickCount();while(GetTickCount()-t<(DWORD)ms)Frame();}
static void Dump(const char*name,int sc){SC&s=scs[sc];if(s.released<0)return;ID3D11Texture2D*t=s.img[s.released],*st=0;D3D11_TEXTURE2D_DESC d;t->GetDesc(&d);d.Usage=D3D11_USAGE_STAGING;d.BindFlags=0;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;g_pDevice->CreateTexture2D(&d,0,&st);ctx->CopyResource(st,t);D3D11_MAPPED_SUBRESOURCE m;if(SUCCEEDED(ctx->Map(st,0,D3D11_MAP_READ,0,&m))){FILE*f=fopen(name,"wb");fprintf(f,"P7\nWIDTH %u\nHEIGHT %u\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n",d.Width,d.Height);for(UINT y=0;y<d.Height;y++)fwrite((char*)m.pData+y*m.RowPitch,1,d.Width*4,f);fclose(f);ctx->Unmap(st,0);}st->Release();}
static const Lay* ByW(int w){for(auto&l:last)if(l.kind==1&&l.sw==w)return&l;return 0;}
static void Dir(const XrVector3f&p,float&yaw,float&pitch){float dx=p.x-head.x,dy=p.y-head.y,dz=p.z-head.z;yaw=atan2f(-dx,-dz)*180/M_PI;pitch=atan2f(dy,sqrtf(dx*dx+dz*dz))*180/M_PI;}
#define L "/user/hand/left/input/"
#define R "/user/hand/right/input/"
static bool KeyDown(int vk){bool d=false;for(auto&k:keys)if(k.first==vk||k.first==-(int)MapVirtualKeyA(vk,MAPVK_VK_TO_VSC))d=k.second;return d;}
static float Diff(float a,float b){return fabsf(AfxVrMath::NormalizeDegrees(a-b));}
// Where the line of the sights is so far out: they are ten centimetres over the hand.
static XrVector3f Meets(float r){const float yw=hand[1].yaw*M_PI/180,pt=hand[1].pitch*M_PI/180,up=.1f;return{hand[1].x-sinf(yw)*(cosf(pt)*r-sinf(pt)*up),hand[1].y+sinf(pt)*r+cosf(pt)*up,hand[1].z-cosf(yw)*(cosf(pt)*r-sinf(pt)*up)};}
// ---- what is in front: 0 the game says nothing of it, 1 the floor, 2 a wall a hand away, 3 numbers that mean something else,
// 4 a wall five metres ahead, and one with its corner at g_corner, a foot before the eyes
static int g_depthKind; static float g_corner=9; static float g_floorY = 1.6f-64/39.37f;
static bool GameDepth(AfxVrGameDepth & out) {
  if (!g_depthKind || last.empty() || last[0].kind) return false;
  const int W=126,H=140; static ID3D11Texture2D * t; static std::vector<float> d((size_t)W*H);
  if (!t) { D3D11_TEXTURE2D_DESC q={};q.Width=W;q.Height=H;q.MipLevels=q.ArraySize=1;q.Format=DXGI_FORMAT_R32_TYPELESS;q.SampleDesc.Count=1;q.BindFlags=D3D11_BIND_SHADER_RESOURCE;g_pDevice->CreateTexture2D(&q,0,&t); }
  /* the whole picture, of which the headset shows a part */const float wide=tanf(applied[1+g_eyeNow][6]*M_PI/360); const XrPosef & e=last[0].eye[g_eyeNow]; const float n=2,far1=8000,from=.1f,to=1;
  for (int y=0;y<H;y++) for (int x=0;x<W;x++) {
    float tx=wide*(2*(x+.5f)/W-1), ty=wide*H/W*(1-2*(y+.5f)/H), w[3];
    AfxVrMath::QuatRotate(e.orientation.x,e.orientation.y,e.orientation.z,e.orientation.w,tx,ty,-1,w[0],w[1],w[2]);
    float z=far1; if (w[1]<-.01f) z=(e.position.y-g_floorY)/-w[1]*39.37f; if (z>far1) z=far1; if (g_depthKind==2&&z>4) z=4;
    if (g_depthKind==4&&w[2]<-.01f) { const float a=(e.position.z+5)/-w[2], b=(e.position.z+.3f)/-w[2]; if (a*39.37f<z) z=a*39.37f; if (e.position.x+w[0]*b>g_corner&&b*39.37f<z) z=b*39.37f; }
    d[(size_t)y*W+x]= g_depthKind==3 ? .5f : from+(to-from)*(far1/(far1-n))*(1-n/z);
  }
  ctx->UpdateSubresource(t,0,0,d.data(),W*4,0); t->AddRef(); out={t,{0,0,(float)W,(float)H},from,to,n,far1}; return true;
}
// ---- reloading by hand and the belt, against a pretend server that does what CS2's does
namespace B = AfxVrBody;
static bool g_server, g_endless; static int magSize=30; static double relAt; static int asked; static size_t keyAt;
static bool IsKey(int k,int vk){return k==vk||k==-(int)MapVirtualKeyA(vk,MAPVK_VK_TO_VSC);}
static void Serve(){ if(!g_server)return; for(;keyAt<keys.size();keyAt++)if(keys[keyAt].second&&IsKey(keys[keyAt].first,'R')){asked++;if(!facts.reloading&&facts.clip<magSize&&facts.reserve>0){facts.reloading=true;relAt=T;}}
  if(facts.reloading&&T-relAt>2.0){const B::Gun*g=B::GunByIndex(facts.item);if(g&&B::kFeedShells==g->feed){facts.clip++;if(!g_endless)facts.reserve--;relAt=T-1.5;if(facts.clip>=magSize||!facts.reserve)facts.reloading=false;}
   else{/* a whole magazine in, and what was left in the old one is gone */facts.clip=g_ownClip=magSize;if(!g_endless)facts.reserve--;facts.reloading=false;}} }
static void Step(int n){for(int i=0;i<n;i++){Serve();Frame();}}
// Until everything that was asked for has been made: the shapes are built on a thread of their own.
static void Built(){DWORD t=GetTickCount();Step(4);while(!MirvVrProps::Settled()&&GetTickCount()-t<60000)Step(4);Step(2);printf("shapes made in %lu ms\n",GetTickCount()-t);}
static void Duck(int d){val2[R "thumbstick"]={0,d?-1.f:0.f};}
static void Put(int h,const float p[3]){hand[h].x=p[0];hand[h].y=p[1];hand[h].z=p[2];}
static void Squeeze(int h){const char*k=h?R "squeeze/force":L "squeeze/force";val[k]=1;Step(3);val[k]=0;Step(3);}
static void AtGun(float f,float u,float r){float d[3];XrQuaternionf q=Q(hand[1].yaw,hand[1].pitch);AfxVrMath::QuatRotate(q.x,q.y,q.z,q.w,r,u,-f,d[0],d[1],d[2]);float p[3]={hand[1].x+d[0],hand[1].y+d[1],hand[1].z+d[2]};Put(0,p);}
static void Carry(std::vector<int> v){facts.carriedCount=0;for(int i:v)facts.carried[facts.carriedCount++]=i;}
static int Coloured(int sc,const char*name){SC&s=scs[sc];if(name)Dump(name,sc);ID3D11Texture2D*t=s.img[s.released],*st=0;D3D11_TEXTURE2D_DESC d;t->GetDesc(&d);d.Usage=D3D11_USAGE_STAGING;d.BindFlags=0;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;g_pDevice->CreateTexture2D(&d,0,&st);ctx->CopyResource(st,t);D3D11_MAPPED_SUBRESOURCE m;int n=0;if(SUCCEEDED(ctx->Map(st,0,D3D11_MAP_READ,0,&m))){for(UINT y=0;y<d.Height;y++){auto*p=(unsigned char*)m.pData+y*m.RowPitch;for(UINT x=0;x<d.Width;x++)if(p[x*4]|p[x*4+1]|p[x*4+2])n++;}ctx->Unmap(st,0);}st->Release();return n;}
static int EyeSc(int e){int k=0;for(auto&s:scs)if(s.second.w==504&&k++==e)return(int)s.first;return 0;}
static int Sent(const char*what){int n=0;for(auto&s:g_sent)n+=!strncmp(s.c_str(),what,strlen(what));return n;}
static bool g_plain;   // the settings that leave grenades and the knife to the buttons
static void For(int ms){DWORD t=GetTickCount();while(GetTickCount()-t<(DWORD)ms)Step(1);Step(5);}
static void Tap(const char*k){val[k]=1;Step(4);val[k]=0;Step(4);}
// one that has not been made ready does not leave the hand
static void NoPin(const char*n){if(g_plain)return;{float l[3]={-.3f,1.3f,-.2f};Put(0,l);}Step(3);leftDown=rightDown=0;Tap(R "trigger/value");Tap(R "b/click");EXPECT(leftDown==0&&rightDown==0,"%s thrown with its pin in",n);}
static void PullPin(const char*n,bool molotov){
  const float eyes[3]={head.x,head.y,head.z};float p[3];keys.clear();keyAt=0;
  if(molotov){B::ToRoom(B::PouchPlace(.62f),eyes,0,p);Put(0,p);Step(4);val[L "squeeze/force"]=1;Step(3);AtGun(0,.15f,0);Step(3);if(facts.item==46){static bool once;if(!once){once=true;For(150);EXPECT(Coloured(EyeSc(0),"rag.pam")>60,"no lighter to be seen");}}For(500);Coloured(EyeSc(0),"lit.pam");}
  else{AtGun(0,.075f,0);Step(4);val[L "squeeze/force"]=1;Step(3);for(int i=1;i<=9;i++){AtGun(0,.075f,-.01f*i);Step(1);}Step(2);}
  val[L "squeeze/force"]=0;Step(4);EXPECT(keys.empty(),"%s: a key while it was made ready",n);{float l[3]={-.3f,1.3f,-.2f};Put(0,l);}Step(3);}
static void Pins(){
  printf("== pins\n");strcpy(facts.weapon,"weapon_flashbang");facts.item=43;facts.weaponId=6243;facts.clip=-1;hand[1]={0,0,.2f,1.35f,-.35f};Step(10);
  AtGun(0,.075f,0);Step(4);EXPECT(Coloured(EyeSc(0),"pin.pam")>30,"no pin to be seen");EXPECT(ByW(640),"no advice");
  // the lever held first, then the pin, then let go
  leftDown=leftUp=0;val[R "trigger/value"]=1;Step(6);EXPECT(leftDown==0,"thrown before the pin");val[L "squeeze/force"]=1;Step(3);for(int i=1;i<=9;i++){AtGun(0,.075f,-.01f*i);Step(1);}Step(4);EXPECT(leftDown==1&&leftUp==0,"held lever, pin out: %d %d",leftDown,leftUp);val[L "squeeze/force"]=0;val[R "trigger/value"]=0;Step(16);EXPECT(leftUp==1,"does not leave the hand");NoPin("second flashbang");
  // put away with the pin out, and taken again
  PullPin("flashbang",false);strcpy(facts.weapon,"weapon_ak47");facts.item=7;facts.weaponId=6001;facts.clip=30;Step(6);leftDown=0;Tap(R "trigger/value");EXPECT(leftDown==1,"gun after a grenade");strcpy(facts.weapon,"weapon_flashbang");facts.item=43;facts.weaponId=6243;facts.clip=-1;Step(6);NoPin("flashbang taken again");
  // a trigger still down from the gun throws nothing, and one still down from the grenade fires nothing
  strcpy(facts.weapon,"weapon_ak47");facts.item=7;facts.weaponId=6001;facts.clip=30;Step(6);leftDown=leftUp=0;val[R "trigger/value"]=1;Step(5);strcpy(facts.weapon,"weapon_flashbang");facts.item=43;facts.weaponId=6243;facts.clip=-1;Step(8);EXPECT(leftDown==1&&leftUp==1,"trigger carried over to a grenade %d %d",leftDown,leftUp);strcpy(facts.weapon,"weapon_ak47");facts.item=7;facts.weaponId=6001;facts.clip=30;Step(8);EXPECT(leftDown==1,"the gun went off by itself");val[R "trigger/value"]=0;Step(4);
  // died with the pin out
  strcpy(facts.weapon,"weapon_flashbang");facts.item=43;facts.weaponId=6243;facts.clip=-1;Step(6);PullPin("flashbang",false);facts.alive=false;facts.health=0;Step(8);facts.alive=true;facts.health=100;Step(8);NoPin("flashbang in a new life");
  // crouching still works beside a grenade
  keys.clear();keyAt=0;{float l[3]={-.3f,1.2f,-.45f};Put(0,l);}Duck(1);Step(4);EXPECT(KeyDown(VK_CONTROL),"cannot crouch with a grenade");Duck(0);Step(4);
  // no left controller: the trigger alone
  g_leftOff=true;For(2600);leftDown=leftUp=0;Tap(R "trigger/value");Step(14);EXPECT(leftDown==1&&leftUp==1,"no left controller, no throw");g_leftOff=false;Step(20);NoPin("flashbang, left controller back");
}
// ---- the knife, swung
static void Arm(float x,float y,float z,float yaw,float pitch,float seconds){Pose a=hand[1];int n=(int)(seconds*90+.5f);for(int i=1;i<=n;i++){float s=(float)i/n;s=s*s*s*(10+s*(-15+6*s));hand[1].x=a.x+(x-a.x)*s;hand[1].y=a.y+(y-a.y)*s;hand[1].z=a.z+(z-a.z)*s;hand[1].yaw=a.yaw+(yaw-a.yaw)*s;hand[1].pitch=a.pitch+(pitch-a.pitch)*s;int l=leftDown+rightDown;Step(1);if(leftDown+rightDown>l){g_hitYaw=camYaw;g_hitPitch=camPitch;}}}
static void Rest(int ms){DWORD t=GetTickCount();while(GetTickCount()-t<(DWORD)ms){int l=leftDown+rightDown;Step(1);if(leftDown+rightDown>l){g_hitYaw=camYaw;g_hitPitch=camPitch;}}}
static bool Hits(int slash,int stab,const char*what){bool ok=leftDown==slash&&leftUp==slash&&rightDown==stab&&rightUp==stab;EXPECT(ok,"%s: %d/%d slashes, %d/%d stabs",what,leftDown,leftUp,rightDown,rightUp);leftDown=leftUp=rightDown=rightUp=0;return ok;}
static void Knife(){
  printf("== knife\n");const int on=g_plain?0:1;const float eyes[3]={0,1.6f,0};float p[3];head={0,0,0,1.6f,0};hand[1]={0,0,.2f,1.35f,-.35f};{float l[3]={-.3f,1.3f,-.2f};Put(0,l);}
  strcpy(facts.weapon,"weapon_knife_butterfly");facts.item=515;facts.weaponId=7000;facts.clip=-1;Carry({7,4,515,44});leftDown=leftUp=rightDown=rightUp=0;Rest(1000);Hits(0,0,"holding still");
  for(int turned=0;turned<2;turned++){
   Arm(.35f,1.35f,-.3f,-50,0,.8f);Rest(300);Hits(0,0,"drawn back");
   for(int i=0;i<3;i++){bool back=i&1;g_log.clear();Arm(back?.35f:-.25f,1.3f,back?-.35f:-.45f,back?-50:60,0,.28f);Rest(900);Hits(on,0,back?"back again":"right to left");
    if(on){float y=0,q=0;size_t at=g_log.rfind("knife slash at ");EXPECT(at!=std::string::npos&&sscanf(g_log.c_str()+at,"knife slash at %f/%f",&y,&q)==2,"nothing logged");printf("slash %d asked %.1f/%.1f, camera %.1f/%.1f\n",i,y,q,g_hitYaw,g_hitPitch);EXPECT(Diff(y,g_hitYaw)<2&&fabsf(q-g_hitPitch)<2,"the attack went another way");EXPECT(Diff(y,AfxVr_YawOffsetDegrees())<40&&q>0&&q<50,"the attack is not where the blade was");}}
   Arm(.2f,1.35f,-.2f,0,0,.8f);Rest(300);Hits(0,0,"back to the middle");Arm(.12f,1.42f,-.72f,0,5,.26f);Rest(900);Hits(0,on,"thrust");if(on)EXPECT(Diff(g_hitYaw,AfxVr_YawOffsetDegrees())<15&&fabsf(g_hitPitch)<20,"thrust at %.1f/%.1f",g_hitYaw-AfxVr_YawOffsetDegrees(),g_hitPitch);
   Arm(.2f,1.35f,-.2f,0,0,.26f);Rest(300);Hits(0,0,"pulled out");
   // where the hand points once it is over
   Rest(500);{const Lay*c=ByW(32);if(c){float cy,cp;Dir(c->pose.position,cy,cp);EXPECT(fabsf(cp+camPitch)<1,"the aim did not come back to the hand");}}
   val2[R "thumbstick"]={1,0};Step(5);val2[R "thumbstick"]={0,0};Rest(300);Hits(0,0,"turned with the stick");
  }
  // the buttons still do it, and a swing on top of one does not count twice
  Tap(R "trigger/value");Hits(1,0,"trigger");Rest(800);Tap(R "b/click");Hits(0,1,"B");Rest(1300);
  val[R "trigger/value"]=1;Step(4);Arm(.35f,1.3f,-.3f,-50,0,.8f);Arm(-.25f,1.3f,-.45f,60,0,.28f);val[R "trigger/value"]=0;Rest(300);Hits(1,0,"swung with the trigger down");Rest(600);
  // shaking, walking
  Arm(.2f,1.35f,-.35f,0,0,.8f);Rest(300);Hits(0,0,"back");for(int i=0;i<200;i++){hand[1].x=.2f+.03f*sinf(i*.62f);hand[1].y=1.35f+.015f*sinf(i*.62f);Step(1);}hand[1].x=.2f;hand[1].y=1.35f;Rest(200);Hits(0,0,"shaking");
  val2[L "thumbstick"]={0,1};for(int i=0;i<100;i++){head.z-=.02f;hand[1].z-=.02f;hand[0].z-=.02f;Step(1);}val2[L "thumbstick"]={0,0};Rest(200);Hits(0,0,"walking");head.z=0;hand[1]={0,0,.2f,1.35f,-.35f};{float l[3]={-.3f,1.3f,-.2f};Put(0,l);}Rest(400);Hits(0,0,"walked back in one step");
  // a grab at the pistol, and at the rifle, as fast as a hand goes
  for(int s:{(int)B::kSlotPistol,(int)B::kSlotPrimary,(int)B::kSlotHe}){B::ToRoom(B::SlotPlace(s,.62f),eyes,0,p);Arm(p[0],p[1],p[2],0,-70,.25f);g_sent.clear();Squeeze(1);bool got=false;for(auto&c:g_sent)got|=c==B::SlotCommand(s);EXPECT(got,"slot %d not taken",s);Hits(0,0,"reaching for the belt");Arm(.2f,1.35f,-.35f,0,0,.7f);Rest(300);leftDown=leftUp=rightDown=rightUp=0;}
  // seen by nobody
  g_rightOff=true;Arm(.35f,1.35f,-.3f,-50,0,.5f);Arm(-.25f,1.3f,-.45f,60,0,.28f);g_rightOff=false;Rest(300);Hits(0,0,"a hand that is not seen");
  Arm(.35f,1.35f,-.3f,-50,0,.8f);Rest(300);
  // on a screen, with a gun, dead, and just drawn
  cursorShowing=true;Wait(400);Arm(-.25f,1.3f,-.45f,60,0,.28f);Rest(200);cursorShowing=false;Wait(500);leftDown=leftUp=rightDown=rightUp=0;Arm(.35f,1.35f,-.3f,-50,0,.8f);Rest(300);Hits(0,0,"after a screen");
  strcpy(facts.weapon,"weapon_ak47");facts.item=7;facts.weaponId=7001;facts.clip=30;Step(4);Arm(-.25f,1.3f,-.45f,60,0,.28f);Rest(200);Hits(0,0,"a gun swung about");
  strcpy(facts.weapon,"weapon_knife_butterfly");facts.item=515;facts.weaponId=7000;facts.clip=-1;Arm(.35f,1.35f,-.3f,-50,0,.28f);Rest(100);Hits(0,0,"while it is drawn");
  Rest(500);Arm(-.25f,1.3f,-.45f,60,0,.28f);Rest(900);Hits(on,0,"and then it swings");
  facts.alive=false;facts.health=0;Step(5);Arm(.35f,1.35f,-.3f,-50,0,.28f);Rest(200);Hits(0,0,"dead");
}
// how many the belt had at the last thing the hands did
static int BeltSays(){size_t at=g_log.rfind(", belt ");int n=-9;if(at!=std::string::npos)sscanf(g_log.c_str()+at,", belt %d",&n);return n;}
static void AtBody(int h,B::Place q,float yaw=0){float e[3]={0,1.6f,0},p[3];B::ToRoom(q,e,yaw,p);Put(h,p);}
static void Gun(int id,int clip,int reserve){strcpy(facts.weapon,id==4?"weapon_glock":"weapon_ak47");facts.item=id;facts.weaponId=8000+id;facts.clip=clip;facts.reserve=reserve;facts.reloading=false;facts.reloadingKnown=true;magSize=B::AmmoFor(B::GunByIndex(id)).rounds;Step(6);}
// A gun with its parts where they are on the model that is drawn.
static const B::Gun*Parts(int id){static std::map<int,B::Gun> all;B::Gun&g=all[id];g=*B::GunByIndex(id);MirvVrGear::GunPlaces p;if(!getenv("CS2GUN")&&g.feed!=B::kFeedNone&&MirvVrProps::PlacesOf(id,p)){g.loadForward=p.grip[2]-p.magazine[2];g.loadUp=p.magazine[1]-p.grip[1];g.cockForward=p.grip[2]-p.slide[2];g.cockUp=p.slide[1]-p.grip[1];g.cockRight=B::IsPump(&g)||fabsf(p.slide[0]-p.grip[0])<.008f?0:p.slide[0]-p.grip[0];}return&g;}
static void Eject(){val[R "thumbstick/click"]=1;Step(3);val[R "thumbstick/click"]=0;Step(4);}
static void TakeOne(){AtBody(0,B::PouchPlace(.62f));Step(3);Squeeze(0);}
static void PutIn(int id){const B::Gun*g=Parts(id);AtGun(g->loadForward,g->loadUp-.05f,0);Step(4);}
static void Work(int id){const B::Gun*g=Parts(id);AtGun(g->cockForward,g->cockUp,g->cockRight);Step(2);val[L "squeeze/force"]=1;Step(2);for(int i=1;i<=8;i++){AtGun(g->cockForward-.01f*i,g->cockUp,g->cockRight);Step(1);}val[L "squeeze/force"]=0;Step(3);}
static bool Fires(){leftDown=0;val[R "trigger/value"]=1;Step(4);val[R "trigger/value"]=0;Step(4);return leftDown==1;}
static bool GotSlot(const char*c){for(auto&s:g_sent)if(s==c)return true;return false;}
static void HoldUp(){hand[1]={0,0,.2f,1.35f,-.35f};hand[0]={0,0,-.3f,1.3f,-.2f};Step(4);}
static void BeltRun(){
  printf("== ammo\n");g_server=true;head={0,0,0,1.6f,0};HoldUp();Carry({7,4,42,44,43});
  // three magazines, and then there are none
  Gun(7,10,3);for(int i=3;i>0;i--){facts.clip=4;Step(3);Eject();TakeOne();EXPECT(BeltSays()==i-1,"belt %d after taking one of %d",BeltSays(),i);PutIn(7);Work(7);EXPECT(BeltSays()==i-1,"belt %d with it in",BeltSays());Step(230);EXPECT(facts.clip==30&&facts.reserve==i-1,"CS2 has %d and %d",facts.clip,facts.reserve);EXPECT(Fires(),"does not fire");}
  facts.clip=4;Step(3);asked=0;Eject();EXPECT(asked==0&&Fires(),"took the last magazine out of the gun");TakeOne();EXPECT(BeltSays()==0,"belt %d",BeltSays());PutIn(7);EXPECT(!strstr(g_log.substr(g_log.rfind("hands on")).c_str(),"loaded"),"loaded out of nothing");EXPECT(ByW(640),"nothing said");
  // full: it stays in
  Gun(4,20,3);asked=0;Eject();EXPECT(asked==0&&Fires(),"took a full magazine out");
  // taken, let go of, taken, put back
  facts.clip=6;Step(2);TakeOne();EXPECT(BeltSays()==2,"belt %d",BeltSays());hand[0]={0,0,-.5f,1.3f,-.5f};Step(3);Squeeze(0);EXPECT(BeltSays()==3,"let go of, belt %d",BeltSays());TakeOne();TakeOne();EXPECT(BeltSays()==3,"put back, belt %d",BeltSays());
  // a magazine of one gun with another in the hand
  TakeOne();Gun(7,10,2);PutIn(7);EXPECT(facts.reserve==2&&Fires(),"a pistol's magazine in a rifle");
  // CS2 breaks its reload off: the magazine that is in, is in
  Gun(7,10,2);Eject();TakeOne();PutIn(7);Work(7);facts.reloading=false;Gun(4,6,3);Step(30);Gun(7,10,2);For(900);Step(230);EXPECT(facts.clip==30&&facts.reserve==1,"broken off: %d and %d",facts.clip,facts.reserve);
  // the mode with endless ammo
  g_infinite=2;g_endless=true;For(1100);Gun(4,6,3);for(int i=0;i<5;i++){facts.clip=3;Step(2);Eject();TakeOne();PutIn(4);Work(4);Step(230);EXPECT(facts.clip==20&&facts.reserve==3,"endless %d %d",facts.clip,facts.reserve);}EXPECT(strstr(g_log.substr(g_log.rfind("hands on")).c_str(),"(endless)"),"does not say so");g_infinite=0;g_endless=false;For(1100);
  // CS2 does not say how many
  Gun(7,10,-1);Eject();TakeOne();EXPECT(strstr(g_log.substr(g_log.rfind("hands on")).c_str(),"taken"),"not known, and none given");facts.reserve=3;Step(5);
  // shells
  {strcpy(facts.weapon,"weapon_nova");facts.item=35;facts.weaponId=8035;facts.clip=2;facts.reserve=32;magSize=8;Carry({35,4,42});Step(6);TakeOne();EXPECT(BeltSays()==31,"shells %d",BeltSays());PutIn(35);Step(420);EXPECT(facts.clip==8&&facts.reserve==26,"tube %d %d",facts.clip,facts.reserve);TakeOne();EXPECT(BeltSays()==25,"shells %d",BeltSays());PutIn(35);EXPECT(BeltSays()==25,"a ninth shell, belt %d",BeltSays());TakeOne();EXPECT(BeltSays()==26,"shell not put back, belt %d",BeltSays());Work(35);EXPECT(Fires(),"shotgun");}
  printf("== belt, all of it\n");Carry({7,4,42,31,49,44,43,45,47,46});
  // put back where it came from, and not when it is fired from the hip
  struct{int id,slot;const char*next;}back[]={{7,B::kSlotPrimary,"slot3"},{4,B::kSlotPistol,"slot3"},{42,B::kSlotKnife,"slot1"}};
  for(auto&b:back){if(b.id==42){strcpy(facts.weapon,"weapon_knife");facts.item=42;facts.weaponId=8042;facts.clip=-1;Step(6);}else Gun(b.id,10,3);
   AtBody(1,B::SlotPlace(b.slot,.62f));hand[1].pitch=0;Step(6);g_sent.clear();Squeeze(1);EXPECT(!GotSlot(b.next),"%d put away from the hip",b.id);
   hand[1].pitch=-70;Step(6);EXPECT(ByW(640),"no word on putting %d back",b.id);g_sent.clear();Squeeze(1);EXPECT(GotSlot(b.next)&&!GotSlot("+voicerecord"),"%d not put back",b.id);HoldUp();}
  Gun(7,10,3);
  // dropped: its place is empty. bought: it is there
  Carry({7,42});Step(3);AtBody(1,B::SlotPlace(B::kSlotPistol,.62f));Step(4);g_sent.clear();Squeeze(1);EXPECT(!GotSlot("slot2"),"a dropped pistol is still there");Carry({7,42,32,48});Step(4);g_sent.clear();Squeeze(1);EXPECT(GotSlot("slot2"),"a bought pistol is not there");
  // two of a kind of place: the one that is not in the hand is still there
  Carry({7,46,48});strcpy(facts.weapon,"weapon_molotov");facts.item=46;facts.weaponId=8046;facts.clip=-1;Step(4);AtBody(1,B::SlotPlace(B::kSlotFire,.62f));Step(4);g_sent.clear();Squeeze(1);EXPECT(GotSlot("slot10"),"the other fire grenade");HoldUp();Carry({7,4,42,44,43});Gun(7,10,3);
  // looked down at, with a neck: everything is where it was
  auto Reach=[&](const char*what,float yaw,float ex,float ey,float ez){for(int sl:{(int)B::kSlotPistol,(int)B::kSlotKnife,(int)B::kSlotHe}){float e[3]={ex,ey,ez},p[3];B::ToRoom(B::SlotPlace(sl,.62f),e,yaw,p);bool got=false;/* a chest that is looked at is drawn back, and what hangs on it goes along */for(int n=0;n<(getenv("BODY")?7:1)&&!got;n++){Put(1,p);Step(5);g_sent.clear();Squeeze(1);got=GotSlot(B::SlotCommand(sl));p[2]+=.05f;}EXPECT(got,"%s: slot %d not reached",what,sl);}HoldUp();};
  Reach("standing",0,0,1.6f,0);
  {const float a=-65*(float)M_PI/180;head={0,-65,0,1.51f+.09f*cosf(a)+.09f*sinf(a),.09f-(.09f*cosf(a)-.09f*sinf(a))};printf("looking down, eyes at %.2f %.2f\n",head.y,head.z);Step(30);float e[3]={0,1.6f,0},p[3];B::ToRoom(B::SlotPlace(B::kSlotHe,.62f),e,0,p);p[2]+=.02f;Reach("looking down",0,0,1.6f,0);}
  head={0,0,0,1.15f,0};Step(30);Reach("sitting",0,0,1.15f,0);head={0,0,.8f,1.75f,-.6f};Step(30);Reach("tall, elsewhere in the room",0,.8f,1.75f,-.6f);head={0,0,0,1.0f,0};Step(30);Reach("on one's knees",0,0,1.0f,0);head={0,0,0,1.6f,0};Step(30);
  // turned with the stick: the body has not moved
  for(int i=0;i<3;i++){val2[R "thumbstick"]={1,0};Step(6);val2[R "thumbstick"]={0,0};Step(6);}Reach("turned with the stick",0,0,1.6f,0);
  // turned round for real, a little and a lot
  for(int i=0;i<900;i++){head.yaw=38;Step(1);}printf("body at %.0f\n",0.f);Reach("turned a little",32,0,1.6f,0);for(int i=0;i<400;i++){head.yaw=-150;Step(1);}Reach("turned a lot",-150,0,1.6f,0);head.yaw=0;Step(500);Reach("and back",0,0,1.6f,0);
  // the right controller is hidden behind the hip for a moment: that is where one reaches
  AtBody(1,B::SlotPlace(B::kSlotPistol,.62f));Step(4);g_rightOff=true;Step(5);g_sent.clear();Squeeze(1);EXPECT(GotSlot("slot2"),"not taken while the hand is hidden");g_rightOff=false;Step(5);HoldUp();
  // the left one: the button reloads, and what it held is on the belt
  Gun(7,10,3);TakeOne();EXPECT(BeltSays()==2,"belt %d",BeltSays());g_leftOff=true;For(2600);asked=0;Eject();Step(230);EXPECT(asked==1&&facts.clip==30&&facts.reserve==2,"no left controller: asked %d, %d and %d",asked,facts.clip,facts.reserve);g_leftOff=false;HoldUp();Step(20);TakeOne();EXPECT(BeltSays()==1,"left controller back, belt %d",BeltSays());TakeOne();
  // died in the middle of it, and a new life
  facts.clip=5;Step(2);Eject();TakeOne();facts.alive=false;facts.health=0;facts.carriedCount=0;Step(10);EXPECT(Coloured(EyeSc(0),0)==0,"belt on a dead player");facts.alive=true;facts.health=100;Carry({7,4,42});Gun(7,30,3);EXPECT(Fires(),"half a reload lived on");facts.clip=9;Step(2);TakeOne();EXPECT(BeltSays()==2,"new life, belt %d",BeltSays());TakeOne();
  // another round: CS2 fills up
  facts.reserve=1;Step(3);Eject();facts.reloading=false;facts.clip=30;facts.reserve=3;Step(4);EXPECT(Fires(),"half a reload in a new round");
  // another map
  Eject();g_level="";cursorShowing=true;facts.valid=false;Wait(500);g_level="de_nuke";cursorShowing=false;facts.valid=true;Carry({7,4,42,44});Gun(7,30,3);Wait(500);HoldUp();EXPECT(Fires(),"half a reload on a new map");Reach("another map",0,0,1.6f,0);
  // a menu up while something is in the hand
  facts.clip=9;Step(2);TakeOne();val[L "trackpad/force"]=1;Step(4);val[L "trackpad/force"]=0;Step(10);val[L "trackpad/force"]=1;Step(4);val[L "trackpad/force"]=0;Step(10);TakeOne();EXPECT(BeltSays()==2||BeltSays()==3,"after the menu, belt %d",BeltSays());}
// The picture that CS2 painted the gun with is found among what it draws it with.
static int g_only=0; // one gun alone: HGUN
static void SkinRun(){
  printf("== skin\n");strcpy(facts.weapon,"weapon_ak47");facts.item=7;facts.weaponId=7070;facts.clip=30;Carry({7,4,42});Step(10);Built();Wait(700);EXPECT(g_AfxVrHidden.gun==1&&g_AfxVrHidden.item==7,"CS2's own gun is not left out: %u %d",(unsigned)g_AfxVrHidden.gun,(int)g_AfxVrHidden.item);
  ID3D11ShaderResourceView*v[3]={};const DXGI_FORMAT f[3]={DXGI_FORMAT_R8G8B8A8_UNORM,DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,DXGI_FORMAT_R8G8B8A8_UNORM_SRGB};const UINT w[3]={1024,64,512};
  for(int i=0;i<3;i++){D3D11_TEXTURE2D_DESC d={};d.Width=d.Height=w[i];d.MipLevels=d.ArraySize=1;d.Format=f[i];d.SampleDesc.Count=1;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;ID3D11Texture2D*t=0;g_pDevice->CreateTexture2D(&d,0,&t);g_pDevice->CreateShaderResourceView(t,0,&v[i]);t->Release();}
  EXPECT(!MirvVrProps::HasSkin(7),"a skin out of nothing");ctx->PSSetShaderResources(0,2,v);MirvVrXr_RenderThread_GunDrawn(ctx);EXPECT(!MirvVrProps::HasSkin(7),"a bump map taken for a skin");ctx->PSSetShaderResources(2,1,&v[2]);MirvVrXr_RenderThread_GunDrawn(ctx);EXPECT(MirvVrProps::HasSkin(7)&&!MirvVrProps::HasSkin(4),"the skin is not seen");
  ID3D11ShaderResourceView*no[3]={};ctx->PSSetShaderResources(0,3,no);for(auto*x:v){x->AddRef();EXPECT(x->Release()==1,"views left lying about");x->Release();}Wait(200);
  strcpy(facts.weapon,"weapon_glock");facts.item=4;facts.weaponId=7071;Step(2);EXPECT(g_AfxVrHidden.item==0,"the last gun's skin on the next");
  g_gunGone=true;For(9000);EXPECT(g_AfxVrHidden.gun==0,"two guns in one hand");g_gunGone=false;strcpy(facts.weapon,"weapon_ak47");facts.item=7;facts.weaponId=7070;
}
// What the player sees is on the monitor, cut to the part of the window that is on it.
static unsigned WindowAt(int x,int y){ID3D11Texture2D*t=0,*st=0;g_pSwapChain->GetBuffer(0,__uuidof(ID3D11Texture2D),(void**)&t);D3D11_TEXTURE2D_DESC d;t->GetDesc(&d);d.Usage=D3D11_USAGE_STAGING;d.BindFlags=0;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;g_pDevice->CreateTexture2D(&d,0,&st);ctx->CopyResource(st,t);D3D11_MAPPED_SUBRESOURCE m;unsigned v=0;if(SUCCEEDED(ctx->Map(st,0,D3D11_MAP_READ,0,&m))){v=*(unsigned*)((char*)m.pData+y*m.RowPitch+4*x);ctx->Unmap(st,0);}st->Release();t->Release();return v;}
static void MirrorRun(){
  printf("== mirror\n");strcpy(facts.weapon,"weapon_ak47");facts.item=7;facts.weaponId=7070;facts.clip=30;Carry({7,4,42});Step(10);Built();hand[1]={0,0,.05f,1.5f,-.35f};Step(6);
  ID3D11Texture2D*w=0;g_pSwapChain->GetBuffer(0,__uuidof(ID3D11Texture2D),(void**)&w);D3D11_TEXTURE2D_DESC d;w->GetDesc(&d);w->Release();
  int lit=0;for(int y=20;y<(int)d.Height;y+=20)for(int x=20;x<(int)d.Width;x+=20)lit+=(WindowAt(x,y)&0xffffff)!=0;printf("window %ux%u, %d points lit\n",d.Width,d.Height,lit);EXPECT(lit>10,"nothing of the player's view on the monitor");EXPECT(g_log.find("the monitor shows what the player sees")!=std::string::npos,"not said");
  cursorShowing=true;Wait(400);{ID3D11Texture2D*b=0;g_pSwapChain->GetBuffer(0,__uuidof(ID3D11Texture2D),(void**)&b);ID3D11RenderTargetView*v=0;g_pDevice->CreateRenderTargetView(b,0,&v);const float no[4]={};ctx->ClearRenderTargetView(v,no);v->Release();b->Release();}Wait(200);lit=0;for(int y=20;y<(int)d.Height;y+=40)for(int x=20;x<(int)d.Width;x+=40)lit+=(WindowAt(x,y)&0xffffff)!=0;EXPECT(lit==0,"over a menu, %d",lit);cursorShowing=false;Wait(400);
}
static void Hands(){
  printf("== hands\n");g_server=true;head={0,0,0,1.6f,0};hand[1]={0,0,.2f,1.35f,-.35f};hand[0]={0,0,-.2f,1.35f,-.3f};
  const float eyes[3]={0,1.6f,0};float p[3];
  bool tag=false;Wait(3500);Wait(54000);EXPECT(Sent("cs2vr_hello 1")==3&&Sent("cs2vr_hello 0")==0&&Sent("cs2vr_pose")==0,"hello %d pose %d",Sent("cs2vr_hello 1"),Sent("cs2vr_pose"));for(auto&s:g_sent){tag|=s=="setinfo name \"[VR] Greg\"";}EXPECT(tag,"name tag");
  float white[4]={0,0,0,1};(void)white;
  int guns[]={1,2,3,4,7,8,9,10,11,13,14,16,17,19,23,24,26,27,28,30,32,33,34,36,38,39,40,60,61,63,64,25,29,35};
  for(int gi:guns){if(gi==2||(g_only&&gi!=g_only))continue;/* a gun in each hand: the button */const B::Gun*g=Parts(gi);strcpy(facts.weapon,"weapon_x");facts.item=gi;facts.weaponId=1000+gi;magSize=B::AmmoFor(g).rounds;facts.clip=magSize/3;facts.reserve=B::AmmoFor(g).spare;facts.reloading=false;facts.reloadingKnown=true;Carry({gi,42});asked=0;
   hand[1].yaw=0;hand[1].pitch=0;{float q[3]={.2f,1.35f,-.35f};Put(1,q);float l[3]={-.3f,1.3f,-.2f};Put(0,l);}Step(5);
   {const DWORD t=GetTickCount();MirvVrGear::GunPlaces p;while(!MirvVrProps::PlacesOf(gi,p)&&GetTickCount()-t<20000)Step(2);Step(2);g=Parts(gi);}/* once it is drawn, where its parts are */
   leftDown=leftUp=0;val[R "trigger/value"]=1;Step(3);EXPECT(leftDown==1,"%s fires first",g->name);val[R "trigger/value"]=0;Step(3);EXPECT(leftUp==1,"%s up",g->name);
   bool shells=g->feed==B::kFeedShells;
   if(!shells){val[R "thumbstick/click"]=1;Step(3);val[R "thumbstick/click"]=0;Step(3);EXPECT(asked==1,"%s asked %d",g->name,asked);
     leftDown=0;val[R "trigger/value"]=1;Step(5);val[R "trigger/value"]=0;Step(3);EXPECT(leftDown==0,"%s fired with no magazine",g->name);}
   B::ToRoom(B::PouchPlace(.62f),eyes,0,p);Put(0,p);Step(3);keys.clear();keyAt=0;Squeeze(0);EXPECT(!KeyDown(VK_CONTROL),"%s crouched at the pouch",g->name);
   if(gi==7){Built();EXPECT(Coloured(EyeSc(0),"eye0.pam")>200,"nothing drawn in the left eye");EXPECT(Coloured(EyeSc(1),"eye1.pam")>200,"nothing drawn in the right eye");}
   AtGun(g->loadForward,g->loadUp-.05f,0);Step(3);
   if(shells)EXPECT(asked==1,"%s asked %d",g->name,asked);
   leftDown=0;val[R "trigger/value"]=1;Step(5);val[R "trigger/value"]=0;Step(3);EXPECT(leftDown==0,"%s fired uncocked",g->name);
   AtGun(g->cockForward,g->cockUp,g->cockRight);Step(2);val[L "squeeze/force"]=1;Step(2);if(gi==7)Coloured(EyeSc(0),"eye2.pam");for(int i=1;i<=8;i++){AtGun(g->cockForward-.01f*i,g->cockUp,g->cockRight);Step(1);}val[L "squeeze/force"]=0;Step(3);
   Step(shells?460:230);leftDown=0;val[R "trigger/value"]=1;Step(3);EXPECT(leftDown==1,"%s fires after the reload",g->name);val[R "trigger/value"]=0;Step(3);EXPECT(facts.clip==magSize,"%s clip %d",g->name,facts.clip);EXPECT(BeltSays()==(shells?BeltSays():facts.reserve)&&facts.reserve==B::AmmoFor(g).spare-(shells?magSize-magSize/3:1),"%s: belt %d, CS2 %d",g->name,BeltSays(),facts.reserve);
  }
  if(g_only)return;
  printf("== belt\n");
  int all[]={7,4,42,31,49,44,43,45,47,46};Carry(std::vector<int>(all,all+10));
  for(int it:all){const B::Gun*g=B::GunByIndex(it);bool rifle=it==7;facts.item=rifle?4:7;facts.weaponId=5000+facts.item;facts.clip=20;magSize=20;g_sent.clear();keys.clear();keyAt=0;
   B::ToRoom(B::SlotPlace(g->slot,.62f),eyes,0,p);Put(1,p);Step(4);const Lay*h=ByW(640);EXPECT(h,"no name over %s",g->name);if(it==4)Dump("hint.pam",h?h->sc:0);Squeeze(1);
   bool got=false,talk=false;for(auto&s:g_sent){got|=s==B::SlotCommand(g->slot);talk|=s=="+voicerecord";}EXPECT(got,"%s not taken",g->name);EXPECT(!talk,"talked while taking %s",g->name);}
  {float q[3]={.2f,1.35f,-.35f};Put(1,q);}Step(4);g_sent.clear();Squeeze(1);{bool talk=false;int n=0;for(auto&s:g_sent){talk|=s=="+voicerecord";n+=s.find("slot")==0;}EXPECT(!talk&&!n,"the right hand talks");}
  head.pitch=-50;Step(40);EXPECT(Coloured(EyeSc(0),"belt.pam")>2000,"belt not drawn");
  // the stick and the pad leave the weapon alone
  wheel=0;keys.clear();keyAt=0;val2[R "thumbstick"]={0,1};Step(5);val2[R "thumbstick"]={0,0};val2[R "trackpad"]={0,.8f};val[R "trackpad/force"]=1;Step(5);val[R "trackpad/force"]=0;Step(5);EXPECT(wheel==0&&keys.size()==2&&IsKey(keys[0].first,'F'),"the pad does not inspect, or the stick changed weapon");
  // every knife there is, and one there is not yet: off the belt, slash, stab, looked over, and no reload in its way
  {const char*names[]={"weapon_knife","weapon_knife_t","weapon_bayonet","weapon_knife_css","weapon_knife_flip","weapon_knife_gut","weapon_knife_karambit","weapon_knife_m9_bayonet","weapon_knife_tactical","weapon_knife_falchion","weapon_knife_survival_bowie","weapon_knife_butterfly","weapon_knife_push","weapon_knife_cord","weapon_knife_canis","weapon_knife_ursus","weapon_knife_gypsy_jackknife","weapon_knife_outdoor","weapon_knife_stiletto","weapon_knife_widowmaker","weapon_knife_skeleton","weapon_knife_kukri","weapon_knife_of_next_year"};const int ids[]={42,59,500,503,505,506,507,508,509,512,514,515,516,517,518,519,520,521,522,523,525,526,650};
   head.pitch=0;Step(60);for(int k=0;k<23;k++){int id=B::Identify(ids[k],names[k]);strcpy(facts.weapon,"weapon_ak47");facts.item=7;facts.weaponId=6000;facts.clip=20;facts.reloading=false;Carry({7,id});
    B::ToRoom(B::SlotPlace(B::kSlotKnife,.62f),eyes,0,p);Put(1,p);Step(4);g_sent.clear();Squeeze(1);bool got=false;for(auto&s:g_sent)got|=s=="slot3";EXPECT(got,"%s not taken",names[k]);
    strcpy(facts.weapon,names[k]);facts.item=id;facts.weaponId=6100+k;facts.clip=-1;{float q[3]={.2f,1.35f,-.35f};Put(1,q);}Step(8);
    leftDown=leftUp=rightDown=rightUp=0;val[R "trigger/value"]=1;Step(4);val[R "trigger/value"]=0;Step(4);val[R "b/click"]=1;Step(4);val[R "b/click"]=0;Step(4);EXPECT(leftDown==1&&leftUp==1&&rightDown==1&&rightUp==1,"%s slash %d %d stab %d %d",names[k],leftDown,leftUp,rightDown,rightUp);
    keys.clear();keyAt=0;val[R "trackpad/force"]=1;Step(5);val[R "trackpad/force"]=0;Step(5);EXPECT(keys.size()==2&&IsKey(keys[0].first,'F'),"%s not looked over",names[k]);
    EXPECT(vmOff[0]!=2||vmOff[1]!=2,"%s is not in the hand",names[k]);}
   // a gun half way through a reload, then a knife, still works as a knife
   strcpy(facts.weapon,"weapon_ak47");facts.item=7;facts.weaponId=6000;facts.clip=10;magSize=30;Step(6);val[R "thumbstick/click"]=1;Step(3);val[R "thumbstick/click"]=0;Step(4);facts.reloading=false;strcpy(facts.weapon,"weapon_knife_butterfly");facts.item=515;facts.weaponId=6111;facts.clip=-1;Step(6);leftDown=0;val[R "trigger/value"]=1;Step(4);val[R "trigger/value"]=0;Step(4);EXPECT(leftDown==1,"no slash after a half done reload");
   // all six grenades: off the belt, pin held, both throws
   const struct{const char*n;int id;const char*slot;}nades[]={{"weapon_hegrenade",44,"slot6"},{"weapon_flashbang",43,"slot7"},{"weapon_smokegrenade",45,"slot8"},{"weapon_decoy",47,"slot9"},{"weapon_molotov",46,"slot10"},{"weapon_incgrenade",48,"slot10"}};
   for(auto&n:nades){strcpy(facts.weapon,"weapon_ak47");facts.item=7;facts.weaponId=6000;facts.clip=30;Carry({7,n.id});B::ToRoom(B::SlotPlace(B::GunByIndex(n.id)->slot,.62f),eyes,0,p);Put(1,p);Step(4);g_sent.clear();Squeeze(1);bool got=false;for(auto&s:g_sent)got|=s==n.slot;EXPECT(got,"%s not taken",n.n);
    strcpy(facts.weapon,n.n);facts.item=n.id;facts.weaponId=6200+n.id;facts.clip=-1;hand[1]={0,0,.2f,1.35f,-.35f};Step(6);
    NoPin(n.n);
    for(int way=0;way<3;way++){Pose keep={0,0,.2f,1.35f,-.35f};hand[1]=keep;Step(60);if(!g_plain)PullPin(n.n,n.id==46);leftDown=leftUp=rightDown=rightUp=0;const char*one=way==1?R "b/click":R "trigger/value";val[one]=1;if(way==2)val[R "b/click"]=1;Step(20);EXPECT((way==1||leftDown==1)&&leftUp==0&&(way==0||rightDown==1)&&rightUp==0,"%s not held (%d)",n.n,way);
     for(int i=0;i<8;i++){hand[1].z-=.05f;hand[1].y+=.02f;Step(1);}val[one]=0;val[R "b/click"]=0;for(int i=0;i<14;i++){hand[1].z-=.02f;Step(1);}EXPECT((way==1||leftUp==1)&&(way==0||rightUp==1)&&leftDown<=1&&rightDown<=1,"%s not thrown (%d)",n.n,way);hand[1]=keep;Step(40);}NoPin(n.n);}
   if(!g_plain)Pins();
   strcpy(facts.weapon,"weapon_ak47");facts.item=7;facts.weaponId=6000;facts.clip=30;Step(10);}
  // turned right round: the belt comes along
  head.pitch=0;for(int i=0;i<200;i++){head.yaw=170;Step(1);}float back=170;Carry({7,4});B::ToRoom(B::SlotPlace(B::kSlotPistol,.62f),eyes,back,p);Put(1,p);Step(4);EXPECT(ByW(640),"belt did not turn");
  // the left controller switched off: the button reloads
  // dead: nothing drawn, nothing taken
  facts.alive=false;facts.health=0;Step(10);EXPECT(Coloured(EyeSc(0),0)==0,"belt on a dead player");EXPECT(!ByW(640),"words for a dead player");
  size_t q=g_log.rfind("graphics card");if(q!=std::string::npos)printf("%s\n",g_log.substr(q>60?q-60:0,140).c_str());
}
// ---- the bomb, planted by hand
#include "MirvVrBomb.h"
static const Lay g_noLay={};
static const Lay & Pad(){const Lay*l=ByW(384);return l?*l:g_noLay;}
static void Tip(float u,float v,float front){const Lay l=Pad();float x=(u-.5f)*l.w,y=(.5f-v)*l.h,d[3];AfxVrMath::QuatRotate(l.pose.orientation.x,l.pose.orientation.y,l.pose.orientation.z,l.pose.orientation.w,x,y,front,d[0],d[1],d[2]);hand[0].yaw=hand[0].pitch=0;hand[0].x=l.pose.position.x+d[0];hand[0].y=l.pose.position.y+d[1];hand[0].z=l.pose.position.z+d[2]+.05f;}
static bool TypeKeys(const char*code){for(;*code;code++){if(!ByW(384)||Pad().w<=0)return false;float u=0,v=0;for(int i=0;i<AfxVrBomb::kKeys;i++){auto k=AfxVrBomb::KeyAt(i);if(k.what==*code){u=(k.x+59)/384.f;v=(k.y+50)/576.f;}}for(float f=.04f;f>-.012f;f-=.008f){Tip(u,v,f);Step(1);if(!ByW(384))return true;}for(float f=-.012f;f<.045f;f+=.012f){Tip(u,v,f);Step(1);if(!ByW(384))return true;}}return true;}
static void Away(){hand[0]={0,0,-.35f,1.25f,-.2f};Step(3);}
static bool g_adds,g_addBusy,g_addsRadio,g_addsRounds,g_addsBarrel;static int g_clipLines;static size_t g_heard;static double g_holdAt;static int g_plants,g_pickups,g_slot5,g_serverArm,g_serverGrab;static bool g_touch;
// CS2 and, where g_adds, the add-on
static void World(){for(;g_heard<g_sent.size();g_heard++){const std::string&c=g_sent[g_heard];
   if(c=="slot5"){g_slot5++;bool has=false;for(int i=0;i<facts.carriedCount;i++)has|=facts.carried[i]==49;if(has){strcpy(facts.weapon,"weapon_c4");facts.item=49;facts.weaponId=4949;facts.clip=-1;}}
   if(g_adds){if(c=="cs2vr_hello 1"||(g_addsRadio&&c=="cs2vr_hello 2")||(g_addsRounds&&c=="cs2vr_hello 3")||(g_addsBarrel&&c=="cs2vr_hello 4"))facts.vrTag=true;if(g_addsRounds&&!strncmp(c.c_str(),"cs2vr_clip ",11)){int item=0,clip=-1;g_clipLines++;EXPECT(sscanf(c.c_str()+11,"%d %d",&item,&clip)==2&&item==facts.item&&clip>=0&&clip<facts.clip,"%s with %d in it",c.c_str(),facts.clip);if(item==facts.item&&clip>=0&&clip<facts.clip&&!facts.reloading)facts.clip=clip;}if(c=="cs2vr_hello 0")facts.vrTag=facts.shotsFromGun=false;if(!g_addBusy&&facts.bombLying){if(c=="cs2vr_bomb arm"){g_serverArm++;facts.bombLying=false;g_plants++;}if(c=="cs2vr_bomb grab"){g_serverGrab++;facts.bombLying=false;Carry({7,49});}}}}
  bool use=KeyDown('E');if(use&&facts.bombLying&&g_touch){facts.bombLying=false;g_pickups++;Carry({7,49});}
  if(facts.item==49&&leftDown>leftUp&&facts.inBombSite){/* by the clock, as in the game */const double t=GetTickCount()*.001;static double since;if(g_holdAt<0){g_holdAt=T;since=t;}if(T-g_holdAt>3.2||t-since>3.2){g_plants++;Carry({7});strcpy(facts.weapon,"weapon_ak47");facts.item=7;facts.weaponId=6001;facts.clip=30;g_holdAt=-1;}}else g_holdAt=-1;}
static void Run(int n){for(int i=0;i<n;i++){World();Step(1);}}
static void RunFor(int ms){DWORD t=GetTickCount();while(GetTickCount()-t<(DWORD)ms)Run(1);Run(3);}
static void Hold(){facts.bombLying=false;Carry({7,49});strcpy(facts.weapon,"weapon_c4");facts.item=49;facts.weaponId=4949;facts.clip=-1;leftDown=leftUp=rightDown=rightUp=0;keys.clear();keyAt=0;g_plants=g_pickups=g_slot5=0;Run(6);}
static void Ak(){Carry({7});strcpy(facts.weapon,"weapon_ak47");facts.item=7;facts.weaponId=6001;facts.clip=30;leftDown=leftUp=0;keys.clear();keyAt=0;g_plants=g_pickups=g_slot5=g_serverArm=g_serverGrab=0;Run(6);}
static void Lie(float ahead,float left){float a=AfxVr_YawOffsetDegrees()*(float)M_PI/180;Ak();facts.bombLying=true;facts.bombId=5151;facts.bombAt[0]=100+ahead*cosf(a)-left*sinf(a);facts.bombAt[1]=200+ahead*sinf(a)+left*cosf(a);facts.bombAt[2]=1;Run(6);}
// The note is there, big enough to read, in view with the pad, and clear of it.
static void NoteOk(const char*what){const Lay*n=ByW(448),*k=ByW(384);EXPECT(n&&k,"%s: no note",what);if(!n||!k)return;EXPECT((int)last.size()<=16,"%d layers",(int)last.size());
 // both on a sphere about the eyes
 auto See=[](const Lay&l,float u,float v,float&yaw,float&pitch){float d[3];AfxVrMath::QuatRotate(l.pose.orientation.x,l.pose.orientation.y,l.pose.orientation.z,l.pose.orientation.w,(u-.5f)*l.w,(.5f-v)*l.h,0,d[0],d[1],d[2]);float x=l.pose.position.x+d[0]-head.x,y=l.pose.position.y+d[1]-head.y,z=l.pose.position.z+d[2]-head.z;yaw=atan2f(x,-z)*57.3f;pitch=atan2f(y,hypotf(x,z))*57.3f;};
 float ny,np,ky,kp,l,r,q;See(*n,.5f,.5f,ny,np);See(*k,.5f,.5f,ky,kp);See(*n,0,.5f,l,q);See(*n,1,.5f,r,q);const float away=sqrtf(powf(n->pose.position.x-head.x,2)+powf(n->pose.position.y-head.y,2)+powf(n->pose.position.z-head.z,2)),wide=2*atanf(.5f*n->w/away)*57.3f;
 // where its corners fall on the pad, seen from the eyes: all below its lower edge
 float highest=99;const float eye[3]={head.x,head.y,head.z},c[3]={k->pose.position.x,k->pose.position.y,k->pose.position.z},kq[4]={k->pose.orientation.x,k->pose.orientation.y,k->pose.orientation.z,k->pose.orientation.w};
 for(float u:{0.f,1.f})for(float v:{0.f,1.f}){float d[3],t,uu,vv;AfxVrMath::QuatRotate(n->pose.orientation.x,n->pose.orientation.y,n->pose.orientation.z,n->pose.orientation.w,(u-.5f)*n->w,(.5f-v)*n->h,0,d[0],d[1],d[2]);float way[3]={n->pose.position.x+d[0]-head.x,n->pose.position.y+d[1]-head.y,n->pose.position.z+d[2]-head.z};if(AfxVrMath::RayQuadHit(eye,way,c,kq,k->w*50,k->h*50,t,uu,vv))highest=fminf(highest,(vv-.5f)*50+.5f);}
 printf("%s: note %.1f deg wide at %.2f m, %.0f below level, pad %.0f, %.2f down the pad\n",what,wide,away,-np,-kp,highest);EXPECT(wide>5.5f&&wide<20,"%s: note %.1f degrees wide",what,wide);EXPECT(highest>1&&highest<90,"%s: note over the keys, %.2f",what,highest);EXPECT(kp-np<45,"%s: note %.0f degrees from the pad",what,kp-np);}
static void Bomb(){
  printf("== bomb\n");head={0,0,0,1.6f,0};hand[1]={0,0,.2f,1.35f,-.35f};Away();facts.team=2;facts.inBombSite=facts.bombSiteKnown=true;g_holdAt=-1;g_touch=true;
  const float eyes[3]={0,1.6f,0};float p[3];Wait(1200);g_heard=g_sent.size();
  // in the hand
  Hold();EXPECT(ByW(384),"no keypad");NoteOk("held");EXPECT((int)last.size()<=16,"%d layers",(int)last.size());{const Lay l=Pad();printf("pad at %.2f %.2f %.2f, %.2f by %.2f\n",l.pose.position.x,l.pose.position.y,l.pose.position.z,l.w,l.h);Dump("pad0.pam",l.sc);}
  Tap(R "trigger/value");Tap(R "b/click");EXPECT(leftDown==0&&rightDown==0,"planted with no code");val[L "trigger/value"]=1;Run(4);EXPECT(!KeyDown('E'),"use plants with no code");val[L "trigger/value"]=0;Run(4);
  EXPECT(TypeKeys("735"),"typing");{const Lay l=Pad();Dump("pad1.pam",l.sc);}TypeKeys("C");Run(3);Away();Run(60);EXPECT(leftDown==0&&g_plants==0,"half a code plants");
  TypeKeys("1111111");/* any keys at all */Away();EXPECT(leftDown==1&&!ByW(384)&&!ByW(448),"right code does not plant: %d",leftDown);Run(330);EXPECT(g_plants==1&&leftUp==1,"plants %d up %d",g_plants,leftUp);leftDown=leftUp=0;Tap(R "trigger/value");EXPECT(leftDown==1,"gun after a plant");
  // walked off, then on with the trigger
  Hold();TypeKeys("7355608");Away();Run(40);EXPECT(leftDown==1,"plant");val2[L "thumbstick"]={0,1};RunFor(400);EXPECT(leftUp==1,"walking does not stop it");val2[L "thumbstick"]={0,0};Run(20);EXPECT(leftDown==1,"started by itself");val[R "trigger/value"]=1;Run(330);val[R "trigger/value"]=0;Run(4);EXPECT(g_plants==1,"not planted with the trigger");EXPECT(leftDown==2,"%d presses",leftDown);
  // out of a site
  facts.inBombSite=false;Hold();TypeKeys("7355608");Away();Run(30);EXPECT(leftDown==0,"plants out of a site");facts.inBombSite=true;Run(3);val[R "trigger/value"]=1;Run(330);val[R "trigger/value"]=0;Run(4);EXPECT(g_plants==1,"code forgotten on the way");
  // the note is not on the belt any more: behind the left hip the hand crouches, as anywhere else
  Hold();B::ToRoom(B::OnBelt(-124,.24f,.62f,.03f),eyes,0,p);Put(0,p);Run(4);keys.clear();Duck(1);Run(6);EXPECT(KeyDown(VK_CONTROL),"cannot crouch with the bomb");Duck(0);Run(4);Away();
  // and it stays on the bomb that is armed already, and moves with the hand
  facts.inBombSite=false;TypeKeys("7355608");Away();Run(30);EXPECT(!ByW(384)&&ByW(448),"no note on an armed bomb");facts.inBombSite=true;Hold();{const Lay a=*ByW(448);hand[1].x+=.1f;Run(3);const Lay b=*ByW(448);EXPECT(fabsf(b.pose.position.x-a.pose.position.x-.1f)<.01f,"note does not go with the bomb");hand[1].x-=.1f;Run(3);}
  Ak();EXPECT(!ByW(448),"note without a bomb");
  // died while typing: a new life starts from nothing
  Hold();TypeKeys("735");facts.alive=false;facts.health=0;Run(6);EXPECT(!ByW(384),"pad of a dead player");Run(6);facts.alive=true;facts.health=100;Hold();RunFor(200);TypeKeys("5608");Away();Run(30);EXPECT(leftDown==0,"half a code lived on");
  // no left controller: the button plants
  g_leftOff=true;For(2600);leftDown=0;val[R "trigger/value"]=1;Run(6);EXPECT(leftDown==1&&!ByW(384),"no left controller, no plant");val[R "trigger/value"]=0;Run(4);g_leftOff=false;Away();RunFor(400);EXPECT(ByW(384),"keypad does not come back");
  // on the ground, without the add-on
  struct{float a,l;}where[]={{40,0},{25,30},{60,-20},{8,0}};
  for(auto&w:where){hand[1]={0,0,.2f,1.35f,-.35f};Away();RunFor(300);Lie(w.a,w.l);const Lay l=Pad();float far_=sqrtf(powf(l.pose.position.x,2)+powf(l.pose.position.y-1.6f,2)+powf(l.pose.position.z,2));printf("lying %.0f %.0f: pad at %.2f %.2f %.2f\n",w.a,w.l,l.pose.position.x,l.pose.position.y,l.pose.position.z);EXPECT(ByW(384)&&far_<.65f&&far_>.25f,"pad %.2f m away",far_);NoteOk("lying");
   leftDown=leftUp=0;TypeKeys("735");EXPECT(facts.bombLying&&g_pickups==0,"typing picks it up");TypeKeys("5608");Away();RunFor(1500);Run(330);EXPECT(g_pickups==1&&g_slot5==1&&g_plants==1,"lying: %d picked up, %d out, %d planted",g_pickups,g_slot5,g_plants);}
  // picked up by hand, and the gun stays quiet
  for(int h=0;h<2;h++){hand[1]={0,0,.2f,1.35f,-.35f};Away();RunFor(300);Lie(40,0);const Lay l=Pad();float g[3]={l.pose.position.x/.85f,1.6f+(l.pose.position.y-.2f-1.6f)/.85f,l.pose.position.z/.85f};leftDown=0;Tap(R "trigger/value");Run(4);EXPECT(leftDown==1&&g_pickups==0,"gun beside the bomb %d %d",leftDown,g_pickups);leftDown=0;Put(h?1:0,g);if(!h){hand[0].y-=.06f;}Run(4);head.pitch=-55;Run(2);Built();EXPECT(Coloured(EyeSc(0),"grab.pam")>100,"nothing to grab to be seen");EXPECT(ByW(640),"no words at the lying bomb");head.pitch=0;Run(2);const char*k=h?R "trigger/value":L "trigger/value";val[k]=1;Run(60);val[k]=0;Run(4);EXPECT(g_pickups==1&&leftDown==0&&g_plants==0&&facts.item==7,"hand %d: %d picked up, %d shots",h,g_pickups,leftDown);}
  // walked over while typing: it comes out, and the rest of the code goes on
  hand[1]={0,0,.2f,1.35f,-.35f};Away();RunFor(300);Lie(40,0);TypeKeys("735");facts.bombLying=false;Carry({7,49});RunFor(150);EXPECT(g_slot5==1&&facts.item==49,"not taken out after a touch");TypeKeys("5608");Away();Run(330);EXPECT(g_plants==1,"code lost at the touch");
  // out of reach of the game's own use key
  g_touch=false;Lie(60,0);TypeKeys("7355608");Away();RunFor(3000);EXPECT(g_plants==0&&g_pickups==0,"magic");g_touch=true;RunFor(6500);Run(400);EXPECT(g_plants<=1,"more than one plant");facts.bombLying=false;
  // a CT has no part in it
  facts.team=3;facts.bombLying=false;Carry({7});Ak();EXPECT(!ByW(384),"keypad for a CT");facts.team=2;
  // everything so far was a server that never answered
  EXPECT(Sent("cs2vr_pose")==0&&Sent("cs2vr_bomb")==0&&Sent("cs2vr_voice")==0&&Sent("cs2vr_hello")<=12,"unanswered: %d %d %d",Sent("cs2vr_pose"),Sent("cs2vr_bomb"),Sent("cs2vr_hello"));
  // the add-on
  printf("== add-on\n");g_sent.clear();g_heard=0;g_adds=true;g_level="de_nuke";RunFor(15500);EXPECT(facts.vrTag&&Sent("cs2vr_hello 1")==1,"no hello");facts.team=2;EXPECT(Sent("setinfo name")==0,"named beside the tag");
  Ak();hand[1]={0,0,.2f,1.35f,-.35f};hand[0]={0,0,-.2f,1.35f,-.35f};g_sent.clear();g_heard=0;{DWORD t=GetTickCount();while(GetTickCount()-t<2000){hand[0].x+=.001f;if(hand[0].x>.1f)hand[0].x=-.2f;Run(1);}int n=Sent("cs2vr_pose");printf("%d poses in 2 s\n",n);EXPECT(n>=25&&n<=42,"%d poses in 2 s",n);}
  hand[0]={0,0,-.2f,1.35f,-.35f};RunFor(300);int v[15]={};auto LastPose=[&](){std::string l;for(auto&s:g_sent)if(!strncmp(s.c_str(),"cs2vr_pose",10))l=s;for(int k=0;k<15;k++)v[k]=-9999;int n=sscanf(l.c_str(),"cs2vr_pose %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d",v,v+1,v+2,v+3,v+4,v+5,v+6,v+7,v+8,v+9,v+10,v+11,v+12,v+13,v+14);printf("%s\n",l.c_str());return n;};{int n=LastPose();EXPECT(n==15&&v[13]==0&&v[14]==0,"%d numbers, item %d gun %d",n,v[13],v[14]);
   // both hands .35 m before and .25 m below the eyes, .2 m to each side
   float a=AfxVr_YawOffsetDegrees()*(float)M_PI/180;for(int h=0;h<2;h++){float f=.35f*39.37f,l=(h?-.2f:.2f)*39.37f;float w[3]={f*cosf(a)-l*sinf(a),f*sinf(a)+l*cosf(a),-.25f*39.37f};for(int k=0;k<3;k++)EXPECT(fabsf(v[1+h*6+k]*.1f-w[k])<1.f,"hand %d axis %d: %.1f want %.1f",h,k,v[1+h*6+k]*.1f,w[k]);EXPECT(Diff(v[1+h*6+4],AfxVr_YawOffsetDegrees())<4&&abs(v[1+h*6+3])<3,"hand %d turned %d %d",h,v[1+h*6+3],v[1+h*6+4]);}}
  // leaning: the server's eyes stay where they are, the hands come along
  {int was=v[7];head.x=.1f;hand[0].x+=.1f;hand[1].x+=.1f;RunFor(300);LastPose();int moved=abs(v[7]-was);printf("leaned .1 m: right hand moved %d tenths along x\n",moved);EXPECT(moved>10,"a lean is not told");head.x=0;hand[0].x-=.1f;hand[1].x-=.1f;RunFor(300);}
  // a reload in words: magazine out, one in the hand, not cocked
  facts.reserve=3;facts.clip=5;facts.reloadingKnown=true;magSize=30;val[R "thumbstick/click"]=1;Run(3);val[R "thumbstick/click"]=0;RunFor(200);LastPose();EXPECT(v[13]==0&&v[14]==1,"magazine out: %d %d",v[13],v[14]);B::ToRoom(B::PouchPlace(.62f),eyes,0,p);Put(0,p);Run(4);val[L "squeeze/force"]=1;Run(3);val[L "squeeze/force"]=0;RunFor(200);LastPose();EXPECT(v[13]==1&&v[14]==1,"magazine in the hand: %d %d",v[13],v[14]);
  g_leftOff=true;RunFor(2800);LastPose();EXPECT(!v[1]&&!v[2]&&!v[3]&&v[13]==0&&v[7],"left controller off: %d %d %d item %d",v[1],v[2],v[3],v[13]);g_leftOff=false;
  // a lying bomb is the server's to arm and to hand over
  Away();RunFor(300);Lie(40,0);facts.weaponId=6002;TypeKeys("7355608");Away();Run(60);EXPECT(g_serverArm==1&&g_plants==1&&g_pickups==0&&g_slot5==0,"add-on arm %d plants %d pickups %d",g_serverArm,g_plants,g_pickups);
  RunFor(300);Lie(40,0);{const Lay l=Pad();float g[3]={l.pose.position.x/.85f,1.6f+(l.pose.position.y-.2f-1.6f)/.85f,l.pose.position.z/.85f};Put(1,g);}Run(4);val[R "trigger/value"]=1;Run(30);val[R "trigger/value"]=0;Run(4);EXPECT(g_serverGrab==1&&g_pickups==0&&leftDown==0,"add-on grab %d",g_serverGrab);
  // dead, or gone from the server: nothing more
  facts.alive=false;facts.health=0;Run(20);g_sent.clear();g_heard=0;RunFor(1200);EXPECT(Sent("cs2vr_pose")==0,"poses of a dead player");facts.alive=true;facts.health=100;RunFor(800);EXPECT(Sent("cs2vr_pose")>0,"no poses in a new life");
  g_adds=false;facts.vrTag=false;RunFor(3500);g_sent.clear();g_heard=0;RunFor(5000);EXPECT(Sent("cs2vr_")==0,"%d lines to an add-on that has gone",Sent("cs2vr_"));
}
// ---- what goes wrong of an evening
static int Sheets(){int n=0;for(auto&l:last)if(l.kind==1&&l.r.extent.height==560&&l.sw!=480/* the map is that high too */)n++;return n;}
static void Trouble(){
  printf("== trouble\n");head={0,0,0,1.6f,0};hand[1]={0,0,.2f,1.35f,-.35f};hand[0]={0,0,-.2f,1.35f,-.3f};
  // the revolver's other fire is a shot too
  strcpy(facts.weapon,"weapon_revolver");facts.item=64;facts.weaponId=2064;facts.clip=3;facts.reserve=8;facts.reloadingKnown=true;Carry({64});Frames(8);
  rightDown=rightUp=0;val[R "b/click"]=1;Frames(4);val[R "b/click"]=0;Frames(4);EXPECT(rightDown==1&&rightUp==1,"revolver's other fire");
  g_server=true;magSize=8;keys.clear();keyAt=0;asked=0;val[R "thumbstick/click"]=1;Step(3);val[R "thumbstick/click"]=0;Step(4);EXPECT(asked==1,"revolver asked %d",asked);
  rightDown=0;val[R "b/click"]=1;Step(4);val[R "b/click"]=0;Step(4);EXPECT(rightDown==0,"revolver fired its other way half way through a reload");
  // the left controller goes flat now, and SteamVR goes on saying where it was
  g_leftOff=true;{DWORD t=GetTickCount();while(GetTickCount()-t<2600)Step(1);}/* the machine may have stood still for all of it */Step(5);leftDown=leftUp=0;val[R "trigger/value"]=1;Step(4);val[R "trigger/value"]=0;Step(4);EXPECT(leftDown==1,"no left controller, and the gun never fires again (%d)",leftDown);
  facts.clip=2;keys.clear();keyAt=0;asked=0;val[R "thumbstick/click"]=1;Step(3);val[R "thumbstick/click"]=0;Step(4);EXPECT(asked==1,"no left controller, no reload");leftDown=0;Step(250);val[R "trigger/value"]=1;Step(4);val[R "trigger/value"]=0;Step(4);EXPECT(leftDown==1,"no left controller, no shot after the reload");
  g_leftOff=false;Step(20);leftDown=0;val[R "trigger/value"]=1;Step(4);val[R "trigger/value"]=0;Step(4);EXPECT(leftDown==1,"left controller back, gun stuck");
  // another window in front for a moment
  keys.clear();g_front=false;val2[L "thumbstick"]={0,1};val[R "trigger/value"]=1;leftDown=0;Frames(6);EXPECT(!KeyDown('W')&&leftDown==0,"typed into another window");g_front=true;Frames(6);EXPECT(KeyDown('W'),"does not walk once the window is back");EXPECT(leftDown==1,"does not fire once the window is back");val[R "trigger/value"]=0;
  // SteamVR's own menu comes up while walking and with the VR menu's button down
  states.push_back(XR_SESSION_STATE_VISIBLE);val[L "trackpad/force"]=1;Frames(1);Frames(6);EXPECT(!KeyDown('W'),"walks on under SteamVR's menu");val[L "trackpad/force"]=0;val2[L "thumbstick"]={0,0};states.push_back(XR_SESSION_STATE_FOCUSED);Frames(10);EXPECT(!ByW(1024),"the VR menu opened by itself");
  // and while a button of CS2's is being clicked
  Con("mirv_vr_pointer send");hand[1].x=0;hand[1].y=1.6f;hand[1].yaw=hand[1].pitch=0;cursorShowing=true;Wait(400);EXPECT(Sheets()==1,"no window to click");leftDown=leftUp=0;val[R "trigger/value"]=1;Frames(5);EXPECT(leftDown==1,"click %d",leftDown);states.push_back(XR_SESSION_STATE_VISIBLE);Frames(30);EXPECT(leftDown==1&&leftUp==1,"%d clicks and %d releases under SteamVR's menu",leftDown,leftUp);val[R "trigger/value"]=0;states.push_back(XR_SESSION_STATE_FOCUSED);Frames(10);
  // Escape, "leave", and another map: its window must not be lying over the game
  g_level="";Wait(200);cursorShowing=false;Wait(300);g_level="de_inferno";Wait(400);EXPECT(Sheets()==0,"the last map's window over the new one");leftDown=0;val[R "trigger/value"]=1;Frames(4);val[R "trigger/value"]=0;Frames(4);EXPECT(leftDown==1,"no controls in the second map");
  // the cursor of CS2's menu still there when the team picker is
  g_level="";cursorShowing=true;Wait(400);g_level="de_nuke";facts.team=0;Wait(400);EXPECT(Sheets()==1,"no window for the team picker");g_sent.clear();val[L "a/click"]=1;Frames(3);val[L "a/click"]=0;Frames(4);{bool j=false;for(auto&s:g_sent)j|=s=="jointeam 2";EXPECT(j,"cannot pick a team");}
  facts.team=2;cursorShowing=false;Wait(400);EXPECT(Sheets()==0,"team picker's window stays");
  // SteamVR is closed in the middle of a walk, and started again
  for(int way=0;way<2;way++){
   keys.clear();val2[L "thumbstick"]={0,1};Frames(5);EXPECT(KeyDown('W'),"walk");
   if(way)g_lost=true;else{states.push_back(XR_SESSION_STATE_STOPPING);states.push_back(XR_SESSION_STATE_EXITING);}
   Frames(10);EXPECT(!KeyDown('W'),"walks on with SteamVR gone (%d)",way);EXPECT(!MirvVrXr_WantsPasses(),"still draws two eyes");EXPECT(fabsf(applied[0][3]-camPitch)<.5f&&fabsf(onceAngles[1]-camYaw)<.5f,"the monitor is not the game's own view");
   Wait(900);EXPECT(g_instances==0&&scs.empty(),"the lost headset is still held on to");val2[L "thumbstick"]={0,0};g_lost=false;
   Con("mirv_vr_xr start");Wait(400);EXPECT(last.size()>2&&MirvVrXr_WantsPasses(),"no picture after SteamVR came back (%d)",way);leftDown=0;val[R "trigger/value"]=1;Frames(4);val[R "trigger/value"]=0;Frames(4);EXPECT(leftDown==1,"no hands after SteamVR came back (%d)",way);}
  // the headset sleeps and wakes in the same session
  states.push_back(XR_SESSION_STATE_STOPPING);states.push_back(XR_SESSION_STATE_IDLE);Frames(30);states.push_back(XR_SESSION_STATE_READY);Wait(400);EXPECT(last.size()>2,"no picture after a nap");
  // CS2 was updated and the camera is read from the wrong place
  for(float bad:{1e30f,-1e30f,1e30f*1e30f}){g_noCamera=bad;val2[L "thumbstick"]={0,1};Frames(20);}val2[L "thumbstick"]={0,0};g_noCamera=0;Wait(400);leftDown=0;val[R "trigger/value"]=1;Frames(4);val[R "trigger/value"]=0;Frames(4);EXPECT(leftDown==1&&fabsf(camYaw)<=180,"no controls after a bad camera");
  // no memory for the pictures: asked again now and then, and it comes good
  MirvVrXr_SessionStop();localized.clear();g_noPictures=true;g_asked=0;MirvVrXr_SessionStart();Wait(1200);printf("asked for pictures %d times\n",g_asked);EXPECT(g_asked<=6,"asked %d times in a second",g_asked);EXPECT(scs.empty(),"%d pictures left lying about",(int)scs.size());g_noPictures=false;Wait(2500);EXPECT(last.size()>2,"no picture once there is room");
}
// ---- standing in CS2's main menu
static size_t g_did;static DWORD g_loadAt;static bool g_loads=true;static std::string g_next;
static void Cs2(){for(;g_did<g_sent.size();g_did++){const std::string&c=g_sent[g_did];if(!strncmp(c.c_str(),"map ",4)){g_next=c.substr(4);g_loadAt=GetTickCount();marks=AfxVrScene::Marks();}if(c=="disconnect"){g_level="";marks=AfxVrScene::Marks();cursorShowing=true;facts.valid=false;}if(c=="gameui_activate")cursorShowing=true;}
  if(g_next.size()&&g_loads){DWORD t=GetTickCount()-g_loadAt;if(t>400&&g_level!=g_next){g_level=g_next;cursorShowing=false;}if(t>1500){marks.character=marks.camera=true;marks.characterAt[0]=500;marks.characterAt[1]=-300;marks.characterAt[2]=20;marks.cameraYaw=90;marks.cameraAt[1]=-400;g_next="";}}}
static void Menu(int ms){DWORD t=GetTickCount();while(GetTickCount()-t<(DWORD)ms){Cs2();Frame();}Cs2();Frames(3);}
static bool InRoom(){return last.size()&&last[0].kind==0&&Sheets()==1;}
static std::string Ini(){char b[4000]="";FILE*f=fopen("set\\cs2vr.ini","r");if(f){b[fread(b,1,3999,f)]=0;fclose(f);}return b;}
static void EyesAt(const char*what,float x,float y,float z,float yaw){float at[3];for(int k=0;k<3;k++)at[k]=(applied[1][k]+applied[2][k])/2;float d=AfxVrMath::NormalizeDegrees((applied[1][4]+AfxVrMath::NormalizeDegrees(applied[2][4]-applied[1][4])/2)-yaw);printf("%s: eyes %.1f %.1f %.1f, %.1f off\n",what,at[0],at[1],at[2],d);EXPECT(fabsf(at[0]-x)<1&&fabsf(at[1]-y)<1&&fabsf(at[2]-z)<1&&fabsf(d)<1,"%s: eyes %.1f %.1f %.1f yaw off by %.1f",what,at[0],at[1],at[2],d);}
// Opens the VR menu, goes to the page of a row and presses it. The menu stays open.
static void PressRow(int item,void(*Menu)(int)){int on=AfxVrSettings::kPagePlay;for(auto&r:AfxVrSettings::MenuRows())if(r.item==item)on=r.page;val[L "trackpad/force"]=1;Menu(60);val[L "trackpad/force"]=0;Menu(100);EXPECT(ByW(1024),"no VR menu");for(int go=0;go<2;go++)for(int page=0,hit=0;page<AfxVrSettings::kPageCount&&!hit;page++)for(float v=.02f;v<1&&!hit;v+=.02f)for(float u=.05f;u<1&&!hit;u+=.1f){auto h=AfxVrSettings::HitMenu(page,u,v);if(go?(page==on&&h.item==item):(h.tab==on)){hit=1;const Lay*m=ByW(1024);if(!m)break;float x=(u-.5f)*m->w,yy=(.5f-v)*m->h,d[3];AfxVrMath::QuatRotate(m->pose.orientation.x,m->pose.orientation.y,m->pose.orientation.z,m->pose.orientation.w,x,yy,0,d[0],d[1],d[2]);float tx=m->pose.position.x+d[0]-hand[1].x,ty=m->pose.position.y+d[1]-hand[1].y,tz=m->pose.position.z+d[2]-hand[1].z;hand[1].yaw=atan2f(-tx,-tz)*180/M_PI;hand[1].pitch=atan2f(ty,hypotf(tx,tz))*180/M_PI;Menu(60);val[R "trigger/value"]=1;Menu(60);val[R "trigger/value"]=0;Menu(60);}}}
static void SceneRun(bool crashed,bool never){
  head={0,0,0,1.6f,0};g_level="";facts.valid=false;cursorShowing=true;leftDown=leftUp=0;keys.clear();
  if(crashed){Menu(9000);EXPECT(Sent("map ")==0,"loads what the last start died of");EXPECT(Ini().find("menuRoom=0")!=std::string::npos,"not switched off");EXPECT(GetFileAttributesA("set\\menu-room")==INVALID_FILE_ATTRIBUTES,"note left");EXPECT(Sheets()==1&&last[0].kind==1,"CS2's menu is not on its screen");return;}
  if(never){g_loads=false;Menu(50000);EXPECT(Sent("map ")==1&&Sent("disconnect")==0,"map %d disconnect %d",Sent("map "),Sent("disconnect"));EXPECT(Sheets()==1&&last[0].kind==1,"no screen while it loads");Menu(6000);EXPECT(Sent("disconnect")==1,"not given up");Menu(9000);EXPECT(Sent("map ")==1&&Sheets()==1&&last[0].kind==1,"CS2's menu is not back");EXPECT(GetFileAttributesA("set\\menu-room")==INVALID_FILE_ATTRIBUTES,"note stays");EXPECT(Ini().find("menuRoom=0")==std::string::npos,"switched off for a slow load");
    Con("mirv_vr_pointer send");hand[1]={0,0,0,1.6f,0};Menu(100);leftDown=0;val[R "trigger/value"]=1;Menu(60);val[R "trigger/value"]=0;Menu(60);EXPECT(leftDown==1,"cannot press CS2's menu");return;}
  Menu(3500);EXPECT(Sent("map ")==0&&Sheets()==1,"too early");Menu(2500);EXPECT(Sent("map de_mirage_vanity")==1,"room not loaded");EXPECT(GetFileAttributesA("set\\menu-room")!=INVALID_FILE_ATTRIBUTES,"no note while it loads");EXPECT(!InRoom(),"world before it is there");
  Menu(4500);EXPECT(InRoom(),"not in the room");EXPECT(GetFileAttributesA("set\\menu-room")==INVALID_FILE_ATTRIBUTES,"note stays");EXPECT(Sent("gameui_activate")==1&&Sent("mirv_panorama")==5,"menu %d dressed %d",Sent("gameui_activate"),Sent("mirv_panorama"));EyesAt("standing",500,-300,84,90);EXPECT(Sent("cs2vr_")==0&&Sent("setinfo")==0&&Sent("exec cs2vr/match")==0,"taken for a match");for(auto&l:last)EXPECT(l.kind!=1||(l.sw!=640&&(l.sw!=32||fabsf(l.pose.position.z)<5)),"crosshair or advice in the menu");
  // point and press: CS2's menu gets it, and nothing else does
  Con("mirv_vr_pointer send");{const Lay*sh=0;for(auto&l:last)if(l.kind==1&&l.r.extent.height==560)sh=&l;EXPECT(sh,"no menu");if(sh){printf("menu at %.2f %.2f %.2f\n",sh->pose.position.x,sh->pose.position.y,sh->pose.position.z);hand[1]={0,0,0,1.6f,0};Menu(100);leftDown=leftUp=0;val[R "trigger/value"]=1;Menu(60);val[R "trigger/value"]=0;Menu(60);EXPECT(leftDown==1&&leftUp==1,"press %d %d",leftDown,leftUp);}}
  // the sticks move the place, turning is about where one stands, and it is kept
  val2[L "thumbstick"]={0,1};Menu(500);val2[L "thumbstick"]={0,0};Menu(50);float y=(applied[1][1]+applied[2][1])/2;printf("walked to %.1f\n",y);EXPECT(y>-290&&y<-200,"walked to %.1f",y);EXPECT(keys.empty(),"%d keys pressed",(int)keys.size());
  val2[R "thumbstick"]={1,0};Menu(60);val2[R "thumbstick"]={0,0};Menu(60);EyesAt("turned",500,y,84,60);EXPECT(InRoom(),"menu gone after a turn");Menu(2400);EXPECT(Ini().find("menuSpot=de_mirage_vanity 500.0 ")!=std::string::npos,"place not kept: %s",Ini().c_str());
  // a lean and a step in the room
  head.x=.5f;Menu(60);{float dx=(applied[1][0]+applied[2][0])/2-500,dy=(applied[1][1]+applied[2][1])/2-y;EXPECT(fabsf(sqrtf(dx*dx+dy*dy)-19.7f)<1.5f,"a step of half a metre moves %.1f",sqrtf(dx*dx+dy*dy));}head.x=0;Menu(60);
  // Escape put the menu away: it comes back
  int up=Sent("gameui_activate");cursorShowing=false;Menu(2800);EXPECT(Sent("gameui_activate")==up+1&&cursorShowing,"menu stays away");
  // a match out of CS2's own menu
  g_sent.clear();g_did=0;g_level="";cursorShowing=true;Menu(800);EXPECT(Sent("map ")==0&&Sheets()==1,"loading shows no screen");g_level="de_inferno";cursorShowing=false;facts.valid=facts.alive=true;facts.team=3;facts.health=100;facts.clip=30;facts.item=7;facts.weaponId=6000;strcpy(facts.weapon,"weapon_ak47");Menu(1200);
  EXPECT(Sent("mirv_panorama")==5,"menu left dressed up");EXPECT(last[0].kind==0&&Sheets()==0,"no match");EXPECT(fabsf((applied[1][0]+applied[2][0])/2-100)<3&&fabsf((applied[1][2]+applied[2][2])/2-64)<3,"still standing in the menu's place");leftDown=0;val[R "trigger/value"]=1;Menu(60);val[R "trigger/value"]=0;Menu(60);EXPECT(leftDown==1,"cannot fire");
  // the server changes its map, and that takes a while: its player stays with it
  g_sent.clear();g_did=0;g_level="";cursorShowing=true;Menu(9000);EXPECT(Sent("map ")==0,"lost between two maps");g_level="de_nuke";cursorShowing=false;Menu(1000);
  // leaving it leads back, to the place that was kept
  auto Press=[&](int item){PressRow(item,Menu);};
  g_sent.clear();g_did=0;Press(AfxVrSettings::kItemLeave);EXPECT(Sent("disconnect")==1,"does not leave");Menu(11500);EXPECT(Sent("map de_mirage_vanity")==1&&InRoom(),"does not come out in the room");EyesAt("back",500,y,84,60);
  // and leaving the room leads to the menu on its screen, which can be stepped out of again
  g_sent.clear();g_did=0;Press(AfxVrSettings::kItemLeave);Menu(8000);EXPECT(Sent("disconnect")==1&&Sent("map ")==0&&Sheets()==1&&last[0].kind==1,"room does not let go");Press(AfxVrSettings::kItemCs2Settings);Menu(11500);EXPECT(Sent("map ")==1&&InRoom(),"no way back in");
  // SteamVR gone and back while in it
  states.push_back(XR_SESSION_STATE_STOPPING);states.push_back(XR_SESSION_STATE_IDLE);Menu(300);EXPECT(!MirvVrXr_WantsPasses(),"draws for no headset");states.push_back(XR_SESSION_STATE_READY);Menu(1500);EXPECT(InRoom(),"no room after a nap");
  // the switch
  g_sent.clear();g_did=0;Press(AfxVrSettings::kItemMenuRoom);val[L "trackpad/force"]=1;Menu(60);val[L "trackpad/force"]=0;Menu(9000);EXPECT(Sent("disconnect")==1&&Sent("map ")==0&&last[0].kind==1,"switch does nothing");
  // a room that is not in the install
  g_noRoom=true;g_sent.clear();g_did=0;Press(AfxVrSettings::kItemMenuRoom);val[L "trackpad/force"]=1;Menu(60);val[L "trackpad/force"]=0;Menu(8000);EXPECT(Sent("map ")==0&&Sheets()==1,"loads a map that is not there");}
// ---- in front of the two sides, and among one's own team
static const Lay*Sign(){for(auto&l:last)if(l.kind==1&&l.r.extent.width==1024&&l.r.extent.height==400)return &l;return 0;}
static bool Dark(){for(auto&l:last)if(l.sw==16)return true;return false;}
static AfxVrStage::Mark Mk(AfxVrStage::Kind k,float x,float y,float yaw,int n,bool mine){AfxVrStage::Mark m;m.kind=k;m.at[0]=x;m.at[1]=y;m.at[2]=300;m.yaw=yaw;m.ordinal=n;m.mine=mine;return m;}
static AfxVrStage::Character Ch(float x,float y,float yaw,int team){AfxVrStage::Character c;c.at[0]=x;c.at[1]=y;c.at[2]=300;c.yaw=yaw;c.team=team;return c;}
// the hand at a place in the map, by the eyes as the game has them
static void AimAt(float x,float y,float z){float e[3];for(int k=0;k<3;k++)e[k]=(applied[1][k]+applied[2][k])/2;const float a=AfxVr_YawOffsetDegrees()*(float)M_PI/180,m=AfxVrMath::kUnitsPerMetre,f=((x-e[0])*cosf(a)+(y-e[1])*sinf(a))/m,l=(-(x-e[0])*sinf(a)+(y-e[1])*cosf(a))/m;const float X=head.x-l-hand[1].x,Y=head.y+(z-e[2])/m-hand[1].y,Z=head.z-f-hand[1].z;hand[1].yaw=atan2f(-X,-Z)*180/(float)M_PI;hand[1].pitch=atan2f(Y,sqrtf(X*X+Z*Z))*180/(float)M_PI;}
static void Pull(){val[R "trigger/value"]=1;Frames(5);val[R "trigger/value"]=0;Frames(5);}
static void StageRun(){
  using namespace AfxVrStage;
  printf("== picking a side\n");Con("mirv_vr_pointer send");head={0,0,0,1.6f,0};hand[1]={0,0,.2f,1.3f,-.3f};g_level="";cursorShowing=true;facts=AfxVrGameFacts();facts.valid=true;Wait(400);
  g_show.marks={Mk(kSelectT,0,50,0,1,false),Mk(kSelectCt,0,-50,0,1,false)};g_show.characters={Ch(0,50,0,2),Ch(0,-50,0,3)};g_film=true;g_filmAt[0]=300;g_filmAt[1]=0;g_filmAt[2]=370;
  g_level="de_mirage";Frames(12);bool dark=false;for(int i=0;i<60;i++){Frame();dark|=Dark();}EXPECT(dark,"no blink on the way there");Wait(900);
  EXPECT(!Dark(),"left in the dark");EXPECT(Sheets()==0,"CS2's window over the two");EXPECT(Sign(),"no sign");EyesAt("in front",90,0,364,180);
  for(int i=0;i<60;i++)Frame();EyesAt("and still",90,0,364,180);
  head.yaw=35;Frames(3);EyesAt("head free",90,0,364,-145);head.yaw=0;Frames(3);
  // a trigger at nothing, then at each of the two, then at the sign
  leftDown=0;g_sent.clear();hand[1].yaw=0;hand[1].pitch=60;Frames(3);Pull();EXPECT(Sent("jointeam")==0,"picked by pointing at the sky");
  AimAt(0,50,345);Frames(3);int marks0=0;for(auto&l:last)marks0+=l.sw==32;EXPECT(marks0>=1,"no pointer");Pull();EXPECT(Sent("jointeam 2 1")==1&&Sent("jointeam")==1,"T: %d of %d",Sent("jointeam 2 1"),Sent("jointeam"));
  AimAt(0,-50,330);Frames(3);Pull();EXPECT(Sent("jointeam 3 1")==1&&Sent("jointeam")==2,"CT: %d",Sent("jointeam 3 1"));EXPECT(leftDown==0,"clicked in CS2's window too: %d",leftDown);
  if(const Lay*g=Sign()){const auto on=[&](float u,float v){const Lay q=*Sign();float d[3];AfxVrMath::QuatRotate(q.pose.orientation.x,q.pose.orientation.y,q.pose.orientation.z,q.pose.orientation.w,(u-.5f)*q.w,(.5f-v)*q.h,0,d[0],d[1],d[2]);const float X=q.pose.position.x+d[0]-hand[1].x,Y=q.pose.position.y+d[1]-hand[1].y,Z=q.pose.position.z+d[2]-hand[1].z;hand[1].yaw=atan2f(-X,-Z)*180/(float)M_PI;hand[1].pitch=atan2f(Y,sqrtf(X*X+Z*Z))*180/(float)M_PI;Frames(3);Pull();};
    printf("sign at %.2f %.2f %.2f\n",g->pose.position.x,g->pose.position.y,g->pose.position.z);
    on(.25f,.42f);EXPECT(Sent("jointeam 3 1")==2,"the sign's left is not the one on the left");on(.75f,.42f);EXPECT(Sent("jointeam 2 1")==2,"sign T");on(.25f,.75f);EXPECT(Sent("jointeam 0 1")==1,"CS2 does not pick");on(.75f,.75f);EXPECT(Sent("jointeam 1 1")==1,"cannot watch");on(.25f,.1f);EXPECT(Sent("jointeam 0 1")==1&&Sent("jointeam 1 1")==1,"the sign's title picks");}
  // the VR menu over it has the hands
  hand[1]={0,0,.2f,1.3f,-.3f};val[L "trackpad/force"]=1;Frames(4);val[L "trackpad/force"]=0;Frames(8);EXPECT(ByW(1024)&&!Sign(),"no VR menu there");AimAt(0,50,345);Frames(3);int had=Sent("jointeam");Pull();EXPECT(Sent("jointeam")==had,"picks through the VR menu");val[L "trackpad/force"]=1;Frames(4);val[L "trackpad/force"]=0;Frames(8);EXPECT(Sign(),"the sign does not come back");
  // on the team, and into the match
  printf("== picked\n");g_film=false;g_show=Seen();cursorShowing=false;camYaw=-70;facts.team=3;facts.alive=true;facts.health=100;facts.clip=30;facts.item=7;facts.weaponId=6000;strcpy(facts.weapon,"weapon_ak47");hand[1]={0,0,.2f,1.3f,-.3f};g_sent.clear();Wait(1200);
  EXPECT(!Sign()&&!Dark()&&Sheets()==0,"still picking");EyesAt("in the match",100,200,64,-70);leftDown=0;Pull();EXPECT(leftDown==1,"cannot fire");
  // the shop is not a scene
  g_show.marks={Mk(kSelectT,0,50,0,1,false),Mk(kSelectCt,0,-50,0,1,false)};cursorShowing=true;Wait(600);EXPECT(Sheets()==1&&!Sign(),"no shop");cursorShowing=false;Wait(400);EXPECT(Sheets()==0,"shop stays");
  // the teams come on, sides switched
  printf("== side switch\n");keys.clear();g_show=Seen();for(int i=0;i<5;i++){g_show.marks.push_back(Mk(kIntroCt,1000,40.0f*i,0,i+1,i==1));g_show.characters.push_back(Ch(1000,40.0f*i,0,3));}
  g_film=true;g_filmAt[0]=1250;g_filmAt[1]=80;g_filmAt[2]=360;g_coming=true;Frames(8);Wait(1100);for(int k=0;k<40&&fabsf((applied[1][0]+applied[2][0])/2-1009)>1.5f;k++)Wait(100);EyesAt("own eyes",1009,40,364,0);for(int i=0;i<200&&Dark();i++)Frame();EXPECT(!Dark(),"dark");
  EXPECT(!ByW(32)&&!Sign()&&Sheets()==0&&last.size()==1,"%d things over the scene",(int)last.size()-1);
  leftDown=0;val2[L "thumbstick"]={0,1};Pull();val2[L "thumbstick"]={0,0};EXPECT(leftDown==0&&keys.empty(),"plays on in the scene");for(int i=0;i<90;i++)Frame();EyesAt("still there",1009,40,364,0);
  val2[R "thumbstick"]={1,0};Frames(5);val2[R "thumbstick"]={0,0};Frames(5);EyesAt("turned",1009,40,364,-30);
  g_coming=false;g_film=false;g_show=Seen();camYaw=15;Wait(1200);EyesAt("back in the match",100,200,64,15);leftDown=0;Pull();EXPECT(leftDown==1,"cannot fire after it");EXPECT(strstr(g_log.c_str(),"at the eyes of the player's own character"),"not told");
  // nobody there is the player: CS2's view, held still
  for(int i=0;i<3;i++){g_show.marks.push_back(Mk(kIntroCt,1000,40.0f*i,0,i+1,false));g_show.characters.push_back(Ch(1000,40.0f*i,0,3));}g_film=true;g_coming=true;Wait(1800);{float x=(applied[1][0]+applied[2][0])/2,y=(applied[1][1]+applied[2][1])/2;for(int i=0;i<60;i++)Frame();float x2=(applied[1][0]+applied[2][0])/2,y2=(applied[1][1]+applied[2][1])/2;printf("held at %.1f %.1f, %.1f %.1f\n",x,y,x2,y2);EXPECT(fabsf(x-1250)<14&&fabsf(x-x2)<.1f&&fabsf(y-y2)<.1f,"CS2's camera swings the player about");}
  // a game that does not say so, and one that is left in the middle of it
  g_comingKnown=false;Wait(1500);EXPECT(!ByW(32),"game does not say");g_level="";g_film=false;g_show=Seen();g_coming=false;g_comingKnown=true;cursorShowing=true;Wait(400);g_level="de_nuke";cursorShowing=false;Wait(1000);EyesAt("another map",100,200,64,camYaw);EXPECT(!Dark(),"dark in another map");
  // switched off
  Con("mirv_vr_xr stop");
}
// ---- the player's own body
static void BodyRun(){
  printf("== body\n");g_inStep=true;Carry({7,4,42,31,44,43,45,47,48});facts.item=7;facts.weaponId=7001;facts.clip=30;facts.reserve=3;facts.feetKnown=true;facts.feetZ=0;facts.onGround=true;facts.pawnId=77;facts.armsId=88;
  hand[0]={0,0,-.25f,1.15f,-.35f};hand[1]={0,0,.2f,1.25f,-.45f};head={0,0,0,1.6f,0};Step(5);Built();head={0,-60,0,1.477f,-.033f};Step(20);
  const int plain=Coloured(EyeSc(0),"body0.pam");Coloured(EyeSc(1),"body1.pam");EXPECT(plain>20000,"no body to be seen: %d",plain);
  EXPECT(g_AfxVrHidden.pawnId==77&&g_AfxVrHidden.armsId==88,"CS2's arms and legs stay");
  // CS2's arms are found and left out, and later they are not
  auto Arms=[](int ms){DWORD t=GetTickCount();while(GetTickCount()-t<(DWORD)ms)Step(1);Step(2);};
  Arms(4000);EXPECT(!strstr(g_log.c_str(),"cannot be left out"),"gave its arms up");int with=Coloured(EyeSc(0),0);g_armsGone=true;Step(70);For(100);EXPECT(strstr(g_log.c_str(),"cannot be left out"),"two pairs of arms");int without=Coloured(EyeSc(0),"noarms.pam");EXPECT(without<with-1500,"its arms are still there: %d %d",with,without);
  g_armsGone=false;Arms(500);EXPECT(strstr(g_log.c_str(),"are found again"),"its arms did not come back");
  // crouched by the button, by oneself, on the floor, far away, spun about
  g_eyeZ=46;Arms(700);EXPECT(Coloured(EyeSc(0),"crouch.pam")>20000,"crouched");g_eyeZ=64;head.y=.8f;Arms(300);EXPECT(Coloured(EyeSc(0),0)>20000,"sitting");head.y=1.477f;
  for(int i=0;i<40;i++){head.yaw+=45;camYaw+=25;Step(1);}head.yaw=0;Arms(600);EXPECT(Coloured(EyeSc(0),0)>20000,"after spinning");
  hand[1]={0,0,3,1.2f,-4};hand[0]={90,80,.01f,1.55f,.01f};Arms(200);hand[0]={0,0,-.25f,1.15f,-.35f};hand[1]={0,0,.2f,1.25f,-.45f};Arms(200);EXPECT(Coloured(EyeSc(0),0)>20000,"after reaching too far");
  // no controllers, off the ground
  g_leftOff=g_rightOff=true;Arms(2600);EXPECT(Coloured(EyeSc(0),0)>15000,"without controllers");g_leftOff=g_rightOff=false;facts.onGround=false;Arms(400);facts.onGround=true;Arms(300);
  // the other team, death, a new life, the menu
  facts.team=2;Built();Arms(300);EXPECT(Coloured(EyeSc(0),"t.pam")>20000,"no body for a T");facts.alive=false;facts.health=0;Step(6);EXPECT(Coloured(EyeSc(0),0)==0,"body of a dead player");EXPECT(g_AfxVrHidden.pawnId==0&&g_AfxVrHidden.armsId==0,"still hides things when dead");facts.alive=true;facts.health=100;facts.team=3;Arms(300);EXPECT(Coloured(EyeSc(0),0)>20000,"no body in a new life");
  // what the game drew: numbers that make no sense are not believed, the floor is, and a wall hides it
  EXPECT(MirvVrProps::DepthProved()==0,"believed without a look");
  g_depthKind=1;for(int i=0;i<200&&!MirvVrProps::DepthProved();i++)Arms(20);EXPECT(MirvVrProps::DepthProved()==1,"the floor is not where it is: %d",MirvVrProps::DepthProved());Arms(100);const int floor=Coloured(EyeSc(0),"floor.pam");EXPECT(floor>plain*8/10,"the floor hides the body: %d of %d",floor,plain);
  g_depthKind=2;Arms(200);const int wall=Coloured(EyeSc(0),"wall.pam");EXPECT(wall<floor/2,"a wall does not hide it: %d of %d",wall,floor);
  g_depthKind=0;Arms(200);EXPECT(Coloured(EyeSc(0),0)>plain*8/10,"without its depth");
  MirvVrProps::Release();g_depthKind=3;for(int i=0;i<900&&!MirvVrProps::DepthProved();i++)Arms(20);EXPECT(MirvVrProps::DepthProved()==-1,"nonsense believed: %d",MirvVrProps::DepthProved());Built();Arms(100);EXPECT(Coloured(EyeSc(0),0)>plain*8/10,"nonsense hides the body");g_depthKind=0;
  // reached for: everything where it is seen
  B::Spots at;{const float e[3]={0,1.6f,0};B::SpotsOf(e,0,.62f,at);}head={0,0,0,1.6f,0};Arms(300);for(int sl:{(int)B::kSlotPistol,(int)B::kSlotKnife,(int)B::kSlotZeus,(int)B::kSlotHe,(int)B::kSlotFlash,(int)B::kSlotSmoke}){float p[3];const float e[3]={0,1.6f,0};B::ToRoom(B::SlotPlace(sl,.62f,true),e,0,p);Put(1,p);Arms(150);g_sent.clear();Squeeze(1);EXPECT(GotSlot(B::SlotCommand(sl)),"slot %d not reached on the body",sl);}
  hand[1]={0,0,.2f,1.25f,-.45f};Con("mirv_vr_xr stop");Step(5);EXPECT(g_AfxVrHidden.pawnId==0&&g_AfxVrHidden.armsId==0,"still hides things without a headset");
}
// ---- the walkie-talkie. What CS2 was told last is what its microphone does.
static bool MicOpen(){bool open=false;for(auto&s:g_sent)if(s=="+voicerecord")open=true;else if(s=="-voicerecord")open=false;return open;}
static void AtRadio(){AtBody(0,B::RadioPlace(.62f,getenv("BODY")!=nullptr));}
static void Off(){hand[0]={0,0,-.3f,1.05f,-.35f};}
static void Grab(){AtRadio();Run(4);val[L "squeeze/force"]=1;Run(4);}
static void Drop(){val[L "squeeze/force"]=0;Run(4);}
static void Button(){val[L "trigger/value"]=1;Run(4);val[L "trigger/value"]=0;Run(4);}
static std::string Voice(){std::string l;for(auto&s:g_sent)if(!strncmp(s.c_str(),"cs2vr_voice",11))l=s;return l;}
static void RadioRun(){
  Carry({7,4,42});Ak();facts.team=3;facts.pawnId=77;hand[1]={0,0,.2f,1.35f,-.35f};AtRadio();g_heard=g_sent.size();RunFor(400);Built();Off();RunFor(300);
  printf("== radio, a server without the add-on\n");EXPECT(!MicOpen(),"open from the start");
  val[L "squeeze/force"]=1;Run(6);EXPECT(!KeyDown(VK_CONTROL)&&!MicOpen(),"a squeeze elsewhere");val[L "squeeze/force"]=0;Run(4);
  val[R "squeeze/force"]=1;Run(6);val[R "squeeze/force"]=0;Run(4);EXPECT(Sent("+voicerecord")==0,"the right hand talks");
  AtRadio();Run(6);EXPECT(ByW(640),"no word at the radio");EXPECT(!MicOpen(),"open without a squeeze");
  keys.clear();keyAt=0;Grab();RunFor(100);EXPECT(MicOpen(),"held and closed");EXPECT(!KeyDown(VK_CONTROL),"crouches with the radio");EXPECT(ByW(640),"no word on who hears it");
  hand[0]={0,60,-.05f,1.42f,-.24f};Run(10);Dump("radio-hint.pam",ByW(640)?ByW(640)->sc:0);EXPECT(MicOpen(),"closed at the mouth");
  keys.clear();keyAt=0;Button();EXPECT(!KeyDown('E')&&keys.empty(),"its button uses");EXPECT(MicOpen()&&Voice().empty(),"red without the add-on: %s",Voice().c_str());
  Drop();EXPECT(!MicOpen(),"open after letting go");RunFor(1500);EXPECT(!MicOpen()&&Sent("+voicerecord")==1,"opened by itself");Off();Run(4);
  val[L "trigger/value"]=1;Run(4);EXPECT(KeyDown('E'),"use is gone");val[L "trigger/value"]=0;Run(4);
  // the chest leans with the arms, so with a body its places are a little off the ones asked for here
  printf("== radio, and the grenade under it, with a gun in the hand\n");Carry({7,4,42,43,44,45,46,47});Run(4);{const bool on=getenv("BODY")!=nullptr;const Pose was=hand[1];float rad[3],he[3];const float e[3]={0,1.6f,0};B::ToRoom(B::RadioPlace(.62f,on),e,0,rad);B::ToRoom(B::SlotPlace(B::kSlotHe,.62f,on),e,0,he);const float part=on?.5f:1.f,offs[5][3]={{0,0,0},{.03f,0,0},{-.03f,0,0},{0,-.03f,0},{0,.02f,-.03f}};
   for(auto&o:offs){float p[3];for(int k=0;k<3;k++)p[k]=rad[k]+o[k]*part;Put(1,p);Run(6);g_sent.clear();g_heard=0;Squeeze(1);for(int s=B::kSlotHe;s<=B::kSlotFire;s++)EXPECT(!GotSlot(B::SlotCommand(s)),"the right hand at the radio takes slot %d",s);EXPECT(!MicOpen(),"the right hand talks at the radio");
    for(int k=0;k<3;k++)p[k]=he[k]+o[k]*part;Put(1,p);Run(6);g_sent.clear();g_heard=0;Squeeze(1);EXPECT(GotSlot("slot6"),"the right hand does not get the grenade");}
   hand[1]=was;Run(6);for(auto&o:offs){float p[3];for(int k=0;k<3;k++)p[k]=he[k]+o[k]*part;Put(0,p);Run(6);g_sent.clear();g_heard=0;val[L "squeeze/force"]=1;Run(8);EXPECT(!MicOpen(),"the left hand at the grenade talks");for(int s=B::kSlotHe;s<=B::kSlotFire;s++)EXPECT(!GotSlot(B::SlotCommand(s)),"the left hand takes slot %d",s);Drop();
    for(int k=0;k<3;k++)p[k]=rad[k]+o[k]*part;Put(0,p);RunFor(1100);g_sent.clear();g_heard=0;val[L "squeeze/force"]=1;Run(8);EXPECT(MicOpen(),"the left hand at the radio does not talk");for(int s=B::kSlotHe;s<=B::kSlotFire;s++)EXPECT(!GotSlot(B::SlotCommand(s)),"the radio takes slot %d",s);Drop();EXPECT(!MicOpen(),"-");}
   // the rifle across the chest, its magazine right under the radio
   const B::Gun*g=Parts(7);facts.clip=12;facts.reserve=90;hand[1]={90,0,rad[0]+g->loadForward,rad[1]-.05f-g->loadUp,rad[2]-.06f};Put(0,rad);RunFor(1100);g_sent.clear();g_heard=0;val[L "squeeze/force"]=1;Run(8);EXPECT(MicOpen(),"a magazine keeps the hand off the radio");Off();Run(8);leftDown=0;val[R "trigger/value"]=1;Run(4);val[R "trigger/value"]=0;Run(4);EXPECT(leftDown==1,"the radio pulled the magazine out");Drop();facts.clip=30;hand[1]=was;Off();RunFor(700);Carry({7,4,42});g_sent.clear();g_heard=0;}
  printf("== radio, everything that must close it\n");
  struct{const char*what;}why[]={{"death"},{"team change"},{"another life"},{"a menu"},{"the VR menu"},{"lost controller"},{"another map"},{"no controller at all"}};
  for(int i=0;i<8;i++){Off();Drop();RunFor(700);Grab();RunFor(700);EXPECT(MicOpen(),"%s: not open before it",why[i].what);
   if(i==0){facts.alive=false;facts.health=0;}if(i==1)facts.team=2;if(i==2)facts.pawnId=78;if(i==3)cursorShowing=true;if(i==4){val[L "trackpad/force"]=1;Run(5);val[L "trackpad/force"]=0;}if(i==5||i==7)g_leftOff=true;if(i==6)g_level="de_nuke";
   RunFor(i==5||i==7?1300:i==3?500:200);EXPECT(!MicOpen(),"%s: still open",why[i].what);
   facts.alive=true;facts.health=100;cursorShowing=false;g_leftOff=false;if(i==4){val[L "trackpad/force"]=1;Run(5);val[L "trackpad/force"]=0;}RunFor(700);
   if(i!=1)EXPECT(!MicOpen(),"%s: open again by itself",why[i].what);Drop();Run(4);EXPECT(!MicOpen(),"%s: open at the end",why[i].what);facts.team=3;}
  Off();RunFor(300);
  printf("== radio, with the add-on\n");facts.vrTag=false;g_adds=g_addsRadio=true;g_sent.clear();g_heard=0;g_level="de_train";RunFor(12000);EXPECT(facts.vrTag&&Sent("cs2vr_hello 2")==1&&Sent("cs2vr_hello 1")==0,"hello");EXPECT(Voice()=="cs2vr_voice team","does not start on the team: %s",Voice().c_str());
  Grab();RunFor(300);EXPECT(MicOpen(),"team");Dump("radio-blue.pam",EyeSc(0));
  g_sent.push_back("+voicerecord");g_heard=g_sent.size();size_t from=g_sent.size();Button();{size_t shut=0,said=0;for(size_t i=from;i<g_sent.size();i++){if(g_sent[i]=="-voicerecord"&&!shut)shut=i+1;if(g_sent[i]=="cs2vr_voice all"&&!said)said=i+1;}EXPECT(shut&&said,"red: closed %d said %d",(int)shut,(int)said);}
  EXPECT(!MicOpen(),"open while it changes");RunFor(900);EXPECT(MicOpen()&&Voice()=="cs2vr_voice all","red is not open");Dump("radio-red.pam",EyeSc(0));
  int n=Sent("cs2vr_voice all");RunFor(5000);n=Sent("cs2vr_voice all")-n;EXPECT(n>=4&&n<=6,"said %d times in 5 s",n);
  // the side changes at half time: closed, and the team said first
  g_sent.clear();g_heard=0;facts.team=2;RunFor(300);/* red may have been said once more in the very frame before it knew */EXPECT(Voice()=="cs2vr_voice team"&&Sent("cs2vr_voice all")<=1&&Sent("-voicerecord")>=1&&!MicOpen(),"half time: %s, all %d, closed %d",Voice().c_str(),Sent("cs2vr_voice all"),Sent("-voicerecord"));
  Drop();Off();RunFor(700);Grab();RunFor(300);EXPECT(MicOpen()&&Voice()=="cs2vr_voice team","a T's team");Dump("radio-orange.pam",EyeSc(0));Drop();EXPECT(!MicOpen(),"at last");
  // the headset taken off with the radio in the hand
  Off();RunFor(300);Grab();RunFor(300);EXPECT(MicOpen(),"before the headset");Con("mirv_vr_xr stop");Run(5);EXPECT(!MicOpen(),"open without a headset");
}
// ---- one hand on the gun or two. How far CS2's aim is from where the wrist points, and
// whether the crosshair goes along with it.
static void Miss(float&up,float&right,float&seen){const float r=15,yw=hand[1].yaw*M_PI/180,pt=hand[1].pitch*M_PI/180;XrVector3f e=Meets(r);float ey,ep;Dir(e,ey,ep);
  right=-AfxVrMath::NormalizeDegrees(camYaw-ey-AfxVr_YawOffsetDegrees());up=-camPitch-ep;seen=0;if(const Lay*c=ByW(32)){float cy,cp;Dir(c->pose.position,cy,cp);seen=hypotf(Diff(cy+AfxVr_YawOffsetDegrees(),camYaw),cp+camPitch);}}
static float Worst(int ms,float*apart=0){float worst=0,off=0;DWORD t=GetTickCount();while(GetTickCount()-t<(DWORD)ms){Run(1);float u,r,s;Miss(u,r,s);worst=fmaxf(worst,hypotf(u,r));off=fmaxf(off,s);}if(apart)*apart=off;return worst;}
static void Front(float more=0){const B::Gun*g=B::GunByIndex(facts.item);AtGun(facts.item==4?.01f:.42f*g->length,(facts.item==4?-.03f:.03f)+more,0);}
// ---- the slide of a loaded gun, pulled again
// Taken hold of once and pulled back and forward so many times.
// Words stay up for a second, which a slow machine is over with before the hand has let go.
static bool g_words;
static void Rack(int id,int times){g_words=false;const B::Gun*g=Parts(id);const bool pump=B::IsPump(g);const float f=pump?.42f*g->length:g->cockForward,u=pump?.03f:g->cockUp,r=pump?0:g->cockRight;AtGun(f,u,r);Run(3);val[L "squeeze/force"]=1;Run(pump?8:3);
  const int e=pump?3:9;/* a pump is quick, or it is a hand moving along the gun */
  for(int n=0;n<times;n++){for(int i=1;i<=e;i++){AtGun(f-.09f/e*i,u,r);Run(1);}for(int i=e-1;i>=0;i--){AtGun(f-.09f/e*i,u,r);Run(1);if(n&&ByW(640))g_words=true;}Run(2);if(ByW(640))g_words=true;}
  val[L "squeeze/force"]=0;Run(3);}
static int Told(const char*what){int n=0;for(size_t p=0;(p=g_log.find(what,p))!=std::string::npos;p++)n++;return n;}
static void Load(int id,int clip,int reserve){static unsigned n=9000;Off();Gun(id,clip,reserve);facts.weaponId=++n;g_ownClip=clip;facts.shotsFired=0;Run(8);g_log.clear();}
static bool Shoots(int more=0){leftDown=0;val[R "trigger/value"]=1;Run(4);const bool did=leftDown==1;if(did){facts.clip--;g_ownClip--;facts.shotsFired=1;}Run(3+more);val[R "trigger/value"]=0;Run(3);facts.shotsFired=0;Run(2);return did;}
static void RackRun(bool off){
  g_server=true;facts.team=3;hand[1]={0,0,.15f,1.35f,-.40f};Off();RunFor(300);Built();
  if(off){printf("== rack, switched off\n");g_own=true;for(int id:{7,4,35}){g_thrown=0;Load(id,5,3);Rack(id,4);EXPECT(g_thrown==0&&Told("hands on")==0&&Shoots(),"%d thrown out",g_thrown);}return;}
  for(int id:{7,4,9,16,25,27,35}){const B::Gun*g=B::GunByIndex(id);const int full=B::AmmoFor(g).rounds,n=full>4?3:2;
    printf("== rack %s, a match that runs here\n",g->name);g_own=true;Load(id,full,3);g_thrown=0;
    Rack(id,1);EXPECT(g_thrown==0&&Told(" cocked")==1,"the first pull: %d thrown, %d cocked",g_thrown,Told(" cocked"));
    Rack(id,n);EXPECT(g_thrown==n&&g_ownClip==full-n&&Told("a round thrown out")==n,"%d pulls: %d thrown, %d in it",n,g_thrown,g_ownClip);
    EXPECT(g_words,"no word of how many are left");Run(12);EXPECT(facts.clip==full-n&&Told("AFXVR: shot")==0,"%d shots that were none, %d in it",Told("AFXVR: shot"),facts.clip);
    EXPECT(Shoots()&&Told("AFXVR: shot")==1,"does not fire after it, or twice: %d",Told("AFXVR: shot"));
    if(g->feed!=B::kFeedShells){Off();Run(3);asked=0;keyAt=keys.size();Eject();EXPECT(asked==1&&facts.reloading,"CS2 is not asked to reload");TakeOne();PutIn(id);RunFor(300);Rack(id,1);for(int k=0;k<250;k++)Run(1);EXPECT(g_ownClip==full&&facts.reserve==2,"%d in it, %d left",g_ownClip,facts.reserve);g_thrown=0;Rack(id,1);EXPECT(g_thrown==1,"after a new magazine: %d thrown",g_thrown);}
    printf("== rack %s, a server with nothing on it\n",g->name);g_own=false;Load(id,full,3);Rack(id,1+n);EXPECT(Told("a round thrown out")==n&&facts.clip==full,"%d thrown, %d in CS2's",Told("a round thrown out"),facts.clip);EXPECT(Sent("cs2vr_clip")==0,"a server without the add-on is told");
    if(g->feed!=B::kFeedShells){/* CS2 thinks it is full and would refuse */Off();Run(3);asked=0;keyAt=keys.size();Eject();EXPECT(!Shoots()&&asked==0,"no magazine in it and it fires, or CS2 was asked: %d",asked);TakeOne();PutIn(id);Rack(id,1);EXPECT(Told(" refused")==0&&Shoots(),"a full one put in by hand does not fire");}
  }
  printf("== rack, seen\n");
  for(int id:{7,4,35}){const Pose was=head,gun=hand[1];Load(id,5,3);Rack(id,1);hand[1]={30,0,-.05f,1.35f,-.45f};head={0,-18,0,1.6f,0};RunFor(1200);const int before=Coloured(EyeSc(0),0);const B::Gun*g=B::GunByIndex(id);const bool pump=B::IsPump(g);const float f=pump?.42f*g->length:g->cockForward,u=pump?.03f:g->cockUp,r=pump?0:g->cockRight;AtGun(f,u,r);Run(3);val[L "squeeze/force"]=1;Run(8);
    for(int i=1;i<=9;i++){AtGun(f-.01f*i,u,r);Run(1);}if(pump)for(int i=8;i>=0;i--){AtGun(f-.01f*i,u,r);Run(1);}Run(9);EXPECT(Told("a round thrown out")==1,"%d thrown out",Told("a round thrown out"));char n[40];sprintf(n,"rack-%d.pam",id);printf("  drawn %d, before %d\n",Coloured(EyeSc(0),n),before);val[L "squeeze/force"]=0;Off();head=was;hand[1]=gun;Run(4);}
  printf("== rack, down to none\n");
  {Load(4,5,0);Rack(4,8);EXPECT(Told("a round thrown out")==5&&!Shoots(),"%d thrown out of 5",Told("a round thrown out"));EXPECT(Told(" refused")==0,"refused by itself");
   Load(7,2,3);Rack(7,3);EXPECT(Told("a round thrown out")==2,"%d thrown out of 2",Told("a round thrown out"));Off();RunFor(700);EXPECT(Told("magazine out")==1&&facts.reloading,"an empty one stays in");TakeOne();PutIn(7);for(int k=0;k<250;k++)Run(1);Rack(7,1);EXPECT(facts.clip==30&&Shoots(),"not loaded again");}
  printf("== rack, by accident\n");
  for(int id:{4,1,35,7,25}){const B::Gun*g=B::GunByIndex(id);const int full=B::AmmoFor(g).rounds;Load(id,full,3);Rack(id,1);g_log.clear();
    for(int k=0;k<4;k++){Off();Run(3);const bool p=g->length<.30f;const float f=p?.01f:.42f*g->length,u=p?-.03f:.03f;AtGun(f,u,0);Run(3);val[L "squeeze/force"]=1;Run(4);
      for(int i=0;i<60;i++){AtGun(f+.025f*sinf(i*.11f)-.02f*(k&1),u+.015f*sinf(i*.17f),.015f*sinf(i*.13f));if(i%20==5){facts.clip--;facts.shotsFired++;}Run(1);}
      facts.shotsFired=0;val[L "squeeze/force"]=0;Run(3);}
    EXPECT(Told("a round thrown out")==0,"%s: %d thrown out by the hand that holds it up",g->name,Told("a round thrown out"));}
  printf("== rack, an add-on that counts along\n");Load(7,30,3);Off();facts.vrTag=false;g_adds=g_addsRadio=g_addsRounds=true;g_sent.clear();g_heard=0;g_level="de_train";RunFor(9500);EXPECT(facts.vrTag&&Sent("cs2vr_hello 3")==1&&Sent("cs2vr_hello 2")==0,"hello");
  Load(7,30,3);g_clipLines=0;Rack(7,4);RunFor(700);EXPECT(facts.clip==27&&g_clipLines>=1&&g_clipLines<=4,"%d in it after %d lines",facts.clip,g_clipLines);EXPECT(Told("AFXVR: shot")==0,"%d shots that were none",Told("AFXVR: shot"));EXPECT(Shoots()&&facts.clip==26,"does not fire");Rack(7,1);RunFor(700);EXPECT(facts.clip==25,"%d in it",facts.clip);
  asked=0;keyAt=keys.size();Off();Run(3);Eject();EXPECT(asked==1&&facts.reloading,"not asked to reload");
}
static void HoldRun(){
  const char*const grip=L "squeeze/force";
  Carry({7,4,42});Ak();facts.team=3;hand[1]={0,0,.15f,1.35f,-.40f};AtRadio();RunFor(400);Built();Off();RunFor(400);float apart=0,w;
  printf("== hold, one hand\n");w=Worst(4000,&apart);printf("  one hand: %.2f degrees off, the crosshair %.2f from the shot\n",w,apart);EXPECT(w>1.2f&&w<5,"one hand: %.2f",w);if(!getenv("BODY"))EXPECT(apart<.7f,"what is seen is not where it goes: %.2f",apart);
  {float u,r,s,top=-99;Miss(u,r,s);for(int i=0;i<8;i++){facts.clip--;facts.shotsFired++;Run(4);Miss(u,r,s);top=fmaxf(top,u);}printf("  spraying: up to %.1f degrees over\n",top);EXPECT(top>4&&top<14,"spraying with one hand: %.1f",top);facts.clip=30;facts.shotsFired=0;RunFor(2500);}
  printf("== hold, two hands\n");Front();Run(6);EXPECT(ByW(640),"no word at the front");if(ByW(640))Dump("hold-hint.pam",ByW(640)->sc);keys.clear();keyAt=0;val[grip]=1;Run(6);EXPECT(!KeyDown(VK_CONTROL),"holding it crouches");EXPECT(g_sent.empty()||!GotSlot("+voicerecord"),"holding it talks");
  RunFor(700);w=Worst(3000,&apart);printf("  from the hip: %.2f\n",w);EXPECT(w<.9f,"two hands from the hip: %.2f",w);
  val[L "trigger/value"]=1;Run(5);EXPECT(!KeyDown(VK_CONTROL)&&KeyDown('E'),"the trigger does not use");val[L "trigger/value"]=0;Run(5);Duck(1);Run(5);EXPECT(KeyDown(VK_CONTROL),"cannot crouch with both hands");Duck(0);Run(5);EXPECT(!KeyDown(VK_CONTROL),"still crouched");
  const Pose stood=head;head={0,0,hand[1].x,hand[1].y+.10f,hand[1].z+.42f};RunFor(1200);w=Worst(3000,&apart);printf("  at the sights: %.2f\n",w);EXPECT(w<.25f,"at the sights: %.2f",w);Dump("hold-sights.pam",EyeSc(0));
  {for(int i=0;i<8;i++){facts.clip--;facts.shotsFired++;Run(4);}w=Worst(300);EXPECT(w<.25f,"spraying with two hands moves the aim itself: %.2f",w);facts.clip=30;facts.shotsFired=0;}
  {Front(.03f);RunFor(500);float u,r,s;Miss(u,r,s);const float want=atan2f(.06f,.42f*B::GunByIndex(7)->length)*180/M_PI-atan2f(.03f,.42f*B::GunByIndex(7)->length)*180/M_PI;printf("  the front hand up 3 cm: %.2f up %.2f right, want %.2f\n",u,r,want);EXPECT(fabsf(u-want)<.8f&&fabsf(r)<.3f,"does not follow the front hand");Front();RunFor(300);}
  val[grip]=0;RunFor(900);w=Worst(3000);EXPECT(w>1.2f,"steady after letting go: %.2f",w);head=stood;
  printf("== hold, not in the way of anything else\n");Off();Run(4);val[grip]=1;Run(5);EXPECT(!KeyDown(VK_CONTROL),"an empty grip crouches");Front();RunFor(200);val[grip]=0;Run(5);
  {const B::Gun*g=Parts(7);facts.clip=12;facts.reserve=90;Run(4);AtGun(g->loadForward,g->loadUp-.05f,0);Run(4);val[grip]=1;Run(3);AtGun(g->loadForward,g->loadUp-.25f,0);Run(5);leftDown=0;val[R "trigger/value"]=1;Run(4);val[R "trigger/value"]=0;EXPECT(leftDown==0,"the magazine did not come out");val[grip]=0;Run(5);PutIn(7);val[grip]=0;facts.weaponId=6005;Run(5);}
  Off();facts.clip=30;Run(4);
  printf("== hold, a pistol\n");strcpy(facts.weapon,"weapon_glock");facts.item=4;facts.weaponId=6002;facts.clip=20;RunFor(700);w=Worst(3000);printf("  one hand: %.2f\n",w);EXPECT(w<.45f,"a pistol in one hand: %.2f",w);
  Front();Run(5);val[grip]=1;Run(5);EXPECT(!KeyDown(VK_CONTROL),"the second hand on a pistol crouches");head={0,0,hand[1].x,hand[1].y+.075f,hand[1].z+.5f};RunFor(900);w=Worst(2000);printf("  two hands at the sights: %.2f\n",w);EXPECT(w<.12f,"a pistol at the sights: %.2f",w);val[grip]=0;Run(5);head=stood;
  printf("== hold, no left controller\n");Ak();facts.weaponId=6009;Off();RunFor(500);EXPECT(Worst(2500)>1,"nothing to compare with");g_leftOff=true;RunFor(3200);w=Worst(1500);EXPECT(w<.2f,"shakes without a left controller: %.2f",w);g_leftOff=false;
  printf("== hold, a knife is not a gun\n");strcpy(facts.weapon,"weapon_knife");facts.item=42;facts.weaponId=6003;facts.clip=-1;RunFor(900);w=Worst(1500);EXPECT(w<.15f,"the knife shakes: %.2f",w);
}
// The other controllers: everything a player does, with each one's own buttons.
static bool g_withBelt; static void With() {
  const bool touch=g_with=="oculus",wand=g_with=="vive_controller"; auto pad=[&](const char*h,float x,float y,int d){val2[std::string(h)+"trackpad"]={x,y};val[std::string(h)+"trackpad/click"]=(float)d;};
  auto up=[&]{val.clear();val2.clear();Frames(8);}; auto sheet=[&]{return Sheets();};
  wheel=0;if(g_withBelt){Carry({7,1,42});Wait(300);   // looking the weapon over is another button where the belt has the weapons
    keys.clear();if(touch)val2[R "thumbstick"]={0,1};else val[R "menu/click"]=1;Frames(5);up();EXPECT(keys.size()==2&&IsKey(keys[0].first,'F'),"inspect %d",(int)keys.size());
    if(g_with=="microsoft"){keys.clear();pad(R,0,0,1);Frames(5);up();EXPECT(keys.size()==2&&IsKey(keys[0].first,'F'),"inspect with the pad %d",(int)keys.size());}
    keys.clear();if(touch)val2[R "thumbstick"]={0,-1};else pad(R,0,-.9f,0);Frames(5);up();{int other=0;for(auto&k:keys)other+=IsKey(k.first,VK_CONTROL)?0:1;EXPECT(!other&&!wheel&&(int)keys.size()==(touch?2:0),"something else than crouching %d of %d",other,(int)keys.size());}return;}
  // walk
  keys.clear();if(wand)val2[L "trackpad"]={0,1};else val2[L "thumbstick"]={0,1};Frames(5);EXPECT(KeyDown('W'),"walk");up();EXPECT(!KeyDown('W'),"walk stop");
  // turn
  float off=AfxVr_YawOffsetDegrees();if(wand)pad(R,.9f,0,1);else val2[R "thumbstick"]={1,0};Frames(5);up();EXPECT(Diff(AfxVr_YawOffsetDegrees(),off)>10,"turn");
  if(wand){off=AfxVr_YawOffsetDegrees();pad(R,.9f,0,0);Frames(5);up();EXPECT(Diff(AfxVr_YawOffsetDegrees(),off)<1,"a resting thumb turned");}
  // jump
  keys.clear();if(touch)val[R "a/click"]=1;else pad(R,0,.9f,1);Frames(4);EXPECT(KeyDown(VK_SPACE),"jump");up();EXPECT(!KeyDown(VK_SPACE),"jump up");
  // the other fire
  rightDown=0;if(touch)val[R "b/click"]=1;else pad(R,0,-.9f,1);Frames(4);EXPECT(rightDown==1,"other fire %d",rightDown);up();
  // fire and use
  leftDown=0;val[R "trigger/value"]=1;Frames(4);EXPECT(leftDown==1,"fire");up();keys.clear();val[L "trigger/value"]=1;Frames(4);EXPECT(KeyDown('E'),"use");up();
  // crouch: a finger that rests is not a grip
  const char*sq=touch?L "squeeze/value":L "squeeze/click";
  if(touch){val[sq]=.4f;Frames(4);EXPECT(!KeyDown(VK_CONTROL),"a resting finger crouched");}
  if(wand)val[sq]=1;else val2[R "thumbstick"]={0,-1};Frames(4);EXPECT(KeyDown(VK_CONTROL),"crouch");up();EXPECT(!KeyDown(VK_CONTROL),"crouch stop");
  if(!wand){val[sq]=1;Frames(4);EXPECT(!KeyDown(VK_CONTROL),"the grip crouches as well");up();}
  // magazine out: with the hand reload off this is the reload key
  keys.clear();if(wand)pad(R,0,0,1);else val[R "thumbstick/click"]=1;Frames(5);up();EXPECT(keys.size()==2&&IsKey(keys[0].first,'R'),"reload %d",(int)keys.size());
  // scoreboard, buy
  if(touch)val[L "x/click"]=1;else if(wand)pad(L,-.9f,0,1);else pad(L,0,.9f,1);For(450);EXPECT(sheet()==1,"scoreboard");up();EXPECT(sheet()==0,"scoreboard away");
  keys.clear();if(touch)val[L "y/click"]=1;else if(wand)pad(L,.9f,0,1);else pad(L,0,-.9f,1);Frames(4);up();{int b=0;for(auto&k:keys)b+=IsKey(k.first,'B')?1:0;EXPECT(b==2,"buy %d of %d",b,(int)keys.size());}/* a wand walks where it is pressed */
  // slow walk: a tap
  auto stick=[&](int d){if(wand)pad(L,0,0,d);else val[L "thumbstick/click"]=(float)d;};
  keys.clear();stick(1);Frames(4);up();EXPECT(KeyDown(VK_SHIFT),"slow walk");stick(1);Frames(4);up();EXPECT(!KeyDown(VK_SHIFT),"slow walk off");
  // the VR menu: the menu button, and Y held, which buys nothing; a tap of it puts the menu away
  auto menu=[&]{return nullptr!=ByW(1024);};EXPECT(!menu(),"menu already up");
  val[L "menu/click"]=1;Frames(4);up();Frames(20);EXPECT(menu(),"menu button");val[L "menu/click"]=1;Frames(4);up();EXPECT(!menu(),"menu button again");
  if(touch){keys.clear();for(int i=0;i<3;i++){val[L "y/click"]=1;if(i<2)Wait(700);else{val[L "y/click"]=0;Frames(4);val[L "y/click"]=1;Wait(700);up();Frames(4);EXPECT(menu(),"held Y again");val[L "y/click"]=1;Frames(4);}up();Frames(20);EXPECT(menu()==(i==0),"held Y %d",i);}{int b=0;for(auto&k:keys)b+=IsKey(k.first,'B')?1:0;EXPECT(b==0,"held Y buys: %d",b);}}
  // the stick opens nothing, however long
  stick(1);Wait(900);up();EXPECT(!menu(),"a held stick opens the menu");if(KeyDown(VK_SHIFT)){stick(1);Frames(4);up();}
  printf("with %s: %d frames had the quad in front\n",g_with.c_str(),g_led);
}

static void SomePlayers(){const char*names[]={"Greg","Ava","Max","Zoe","Ivan","Bot Kyle","Bot Nate","Bot Ringo","Bot Vitaliy","Bot Gunner"};players.clear();for(int i=0;i<10;i++){AfxVrHud::Player p;p.team=i<5?3:2;p.alive=i!=2&&i!=7&&i!=8;p.me=!i;strcpy(p.name,names[i]);players.push_back(p);}}
// What came with 1.2.0: a gun in each hand, reloading by itself, the display in a match.
// The left forearm across the chest, its hand to the right. `lean` degrees the back of it comes up
// from the front: 90 is level, 0 looks at the chest.
static void WatchArm(float x,float y,float z,float lean){
  const float a=lean*(float)M_PI/180;const MirvVrFigure::V3 f=MirvVrFigure::Unit(MirvVrFigure::Vec(1,0,-.12f),MirvVrFigure::Vec(1,0,0)),b0=MirvVrFigure::Vec(0,sinf(a),cosf(a)),b=MirvVrFigure::Unit(b0-f*MirvVrFigure::Dot(b0,f),b0),t=MirvVrFigure::Cross(f,b);
  MirvVrFigure::Turn3 g;g.y=f*-1.f;g.z=t*-1.f;g.x=MirvVrFigure::Cross(g.y,g.z);const float w=sqrtf(fmaxf(0,1+g.x.x+g.y.y+g.z.z))/2;
  // the largest part first, as this can be half way round
  const float X=sqrtf(fmaxf(0,1+g.x.x-g.y.y-g.z.z))/2,Y=sqrtf(fmaxf(0,1-g.x.x+g.y.y-g.z.z))/2,Z=sqrtf(fmaxf(0,1-g.x.x-g.y.y+g.z.z))/2;
  if(w>=X&&w>=Y&&w>=Z)g_leftTurn={(g.y.z-g.z.y)/(4*w),(g.z.x-g.x.z)/(4*w),(g.x.y-g.y.x)/(4*w),w};
  else if(X>=Y&&X>=Z)g_leftTurn={X,(g.y.x+g.x.y)/(4*X),(g.z.x+g.x.z)/(4*X),(g.y.z-g.z.y)/(4*X)};
  else if(Y>=Z)g_leftTurn={(g.y.x+g.x.y)/(4*Y),Y,(g.z.y+g.y.z)/(4*Y),(g.z.x-g.x.z)/(4*Y)};
  else g_leftTurn={(g.z.x+g.x.z)/(4*Z),(g.z.y+g.y.z)/(4*Z),Z,(g.x.y-g.y.x)/(4*Z)};
  g_wrung=true;hand[0]={0,0,x,y,z};}
// The Dual Berettas: CS2 has one count, one aim and one button, and fires a moment after that goes down.
static int g_pairSeen,g_pairShots;static float g_pairAt[40];
static void Fire(int n){for(int i=0;i<n;i++){Step(1);if(leftUp>=leftDown)facts.shotsFired=0;if(leftDown>g_pairSeen){g_pairSeen=leftDown;if(facts.clip>0&&!facts.reloading){if(g_pairShots<40)g_pairAt[g_pairShots]=camYaw;g_pairShots++;facts.clip--;facts.shotsFired=1;}}}}
static void PairRun(){
  printf("== a pair, a gun and a trigger for each\n");g_server=true;head={0,0,0,1.6f,0};hand[1]={0,0,.2f,1.35f,-.35f};hand[0]={25,0,-.2f,1.35f,-.35f};strcpy(facts.weapon,"weapon_elite");facts.item=2;facts.weaponId=3002;facts.clip=6;magSize=30;facts.reserve=3;facts.reloadingKnown=true;Carry({2,42});Step(10);Built();Frames(80);
  auto Pull=[&](bool l,bool r,int n=1){for(int i=0;i<n;i++){if(l)val[L "trigger/value"]=1;if(r)val[R "trigger/value"]=1;Fire(4);val[L "trigger/value"]=val[R "trigger/value"]=0;DWORD t=GetTickCount();while(GetTickCount()-t<450)Fire(1);Fire(12);}};
  auto Begin=[&](){leftDown=leftUp=0;g_pairSeen=g_pairShots=0;g_log.clear();};auto Went=[&](int i,float w){return Diff(g_pairAt[i],w)<2;};const float at=camYaw;
  Begin();Pull(true,false,3);EXPECT(g_pairShots==3&&facts.clip==3&&Told("in the left hand")==3,"left: %d shots, %d in it, %d told",g_pairShots,facts.clip,Told("in the left hand"));for(int i=0;i<3;i++)EXPECT(Went(i,at+25),"left shot %d went to %.1f",i,g_pairAt[i]);
  Begin();val[L "trigger/value"]=1;Step(3);EXPECT(ByW(640),"no word that it is empty");val[L "trigger/value"]=0;Step(3);Pull(true,false,2);EXPECT(g_pairShots==0&&leftDown==0&&facts.clip==3,"an empty left one fires: %d",g_pairShots);
  Begin();Pull(false,true,2);EXPECT(g_pairShots==2&&facts.clip==1&&Told("in the left hand")==0,"right: %d shots, %d in it",g_pairShots,facts.clip);for(int i=0;i<2;i++)EXPECT(Went(i,at),"right shot %d went to %.1f",i,g_pairAt[i]);
  // put away, drawn again: the last one is still in the right gun
  strcpy(facts.weapon,"weapon_knife");facts.item=42;facts.weaponId=3042;const int had=facts.clip;facts.clip=-1;Step(20);strcpy(facts.weapon,"weapon_elite");facts.item=2;facts.weaponId=3002;facts.clip=had;Step(20);Begin();Pull(true,false);EXPECT(g_pairShots==0,"the left one has something after a change of weapons");
  asked=0;keyAt=keys.size();val[R "thumbstick/click"]=1;Step(2);val[R "thumbstick/click"]=0;DWORD t=GetTickCount();while(facts.clip<30&&GetTickCount()-t<40000)Fire(1);Fire(20);EXPECT(asked==1&&facts.clip==30,"not reloaded: %d, asked %d",facts.clip,asked);
  Begin();Pull(true,true,2);EXPECT(g_pairShots==4&&Told("in the left hand")==2&&facts.clip==26,"both at once: %d shots, %d of the left",g_pairShots,Told("in the left hand"));
  // reloaded at the hips: the right one, the left one after it out of the same magazine, and both
  {printf("== a pair, at the hips\n");const float eyes[3]={0,1.6f,0};float hip[2][3];B::ToRoom(B::PouchPlace(.62f),eyes,0,hip[0]);B::ToRoom(B::SlotPlace(B::kSlotPistol,.62f),eyes,0,hip[1]);const Pose up[2]={hand[0],hand[1]};
   const auto Down=[&](int h){hand[h].pitch=-70;Put(h,hip[h]);};const auto Up=[&](int h){hand[h]=up[h];};const auto Filled=[&](int want){DWORD t=GetTickCount();while(facts.clip<want&&GetTickCount()-t<40000)Fire(1);Fire(8);};const auto Stay=[&](int ms){DWORD t=GetTickCount();while(GetTickCount()-t<(DWORD)ms)Fire(1);Fire(8);};
   Begin();Pull(true,true,3);EXPECT(facts.clip==20,"%d in it",facts.clip);/* 10 and 10 */
   int had=facts.reserve;asked=0;keyAt=keys.size();g_sent.clear();Down(1);Stay(500);EXPECT(asked==1&&facts.reloading,"the right hip reloads nothing: %d",asked);val[R "squeeze/force"]=1;Step(3);val[R "squeeze/force"]=0;Step(3);EXPECT(g_sent.empty(),"put away while it is reloaded: %s",g_sent.empty()?"":g_sent[0].c_str());
   Filled(30);EXPECT(facts.clip==30&&facts.reserve==had-1,"%d in it, %d left",facts.clip,facts.reserve);Stay(1500);EXPECT(asked==1,"an arm that hangs there reloads again");Up(1);Fire(20);
   Begin();Pull(true,false,1);EXPECT(g_pairShots==1&&Told("in the left hand")==1,"left does not fire");
   Down(0);Stay(600);Up(0);Stay(4000);EXPECT(asked==2,"what was fired in between is made up for: %d",asked);Filled(30);
   facts.reserve=3;Fire(3);Begin();Pull(true,true,1);had=facts.reserve;asked=0;Down(0);Down(1);Stay(500);Filled(30);EXPECT(asked==1&&facts.reserve==had-1,"both: asked %d times, %d left",asked,facts.reserve);Up(0);Up(1);Fire(20);
   asked=0;Down(0);Down(1);Stay(500);EXPECT(asked==0,"a full pair is reloaded");Up(0);Up(1);Fire(20);facts.reserve=3;}
  printf("== a pair, one trigger for both\n");const auto Slow=[](int ms){Wait(ms*4);};PressRow(AfxVrSettings::kItemOnePull,Slow);val[L "trackpad/force"]=1;Wait(240);val[L "trackpad/force"]=0;Wait(300);EXPECT(!ByW(1024),"menu stays");EXPECT(Ini().find("onePull=1")!=std::string::npos,"not kept");hand[1]={0,0,.2f,1.35f,-.35f};Frames(80);
  Begin();Pull(false,true,4);EXPECT(g_pairShots==4&&Told("in the left hand")==2,"%d shots, %d of the left",g_pairShots,Told("in the left hand"));for(int i=0;i<4;i++)EXPECT(Went(i,i%2?at:at+25),"shot %d went to %.1f",i,g_pairAt[i]);
  keys.clear();val[L "trigger/value"]=1;Fire(4);EXPECT(KeyDown('E')&&g_pairShots==4,"the left trigger is not use");val[L "trigger/value"]=0;Fire(4);EXPECT(!KeyDown('E'),"use stays down");
  // no left hand: every round goes where the right one points, to the last
  printf("== a pair, no left controller\n");g_leftOff=true;For(2600);facts.clip=3;Fire(10);Begin();Pull(false,true,3);EXPECT(g_pairShots==3&&facts.clip==0,"%d shots, %d left",g_pairShots,facts.clip);for(int i=0;i<3;i++)EXPECT(Went(i,at),"shot %d went to %.1f",i,g_pairAt[i]);g_leftOff=false;}
static void NewRun(){
  printf("== a pair\n");hand[1]={0,0,.2f,1.35f,-.35f};hand[0]={25,0,-.2f,1.35f,-.35f};strcpy(facts.weapon,"weapon_elite");facts.item=2;facts.weaponId=2002;facts.clip=30;magSize=30;facts.reserve=3;facts.reloadingKnown=true;Carry({2,42});Step(10);Built();Frames(80);
  auto Shoot=[&](const char*k,float want,const char*what){keys.clear();leftDown=leftUp=0;const float was=camYaw;val[k]=1;float at=999;int down=0;for(int i=0;i<40;i++){Step(1);if(leftDown>down){down=leftDown;at=camYaw;}Sleep(8);if(i==15)val[k]=0;}EXPECT(leftDown==1&&leftUp==1,"%s: %d shots, %d ups",what,leftDown,leftUp);EXPECT(Diff(at,was+want)<1.5f,"%s went to %.1f, want %.1f",what,at,was+want);EXPECT(!KeyDown('E'),"%s uses",what);Frames(60);EXPECT(Diff(camYaw,was)<1,"the aim did not come back, %.1f from %.1f",camYaw,was);};
  Shoot(R "trigger/value",0,"right");Shoot(L "trigger/value",25,"left");Shoot(R "trigger/value",0,"right again");
  keys.clear();val[R "b/click"]=1;Step(3);EXPECT(KeyDown('E'),"B does not use");val[R "b/click"]=0;Step(3);EXPECT(!KeyDown('E')&&rightDown==0,"B goes on");
  // the left one is a gun, so the grip has nothing to hold
  g_leftOff=true;For(2600);keys.clear();leftDown=leftUp=0;Tap(R "trigger/value");EXPECT(leftDown==1,"no left controller, no shot");g_leftOff=false;For(400);
  printf("== reloading by itself\n");g_server=true;asked=0;keyAt=0;keys.clear();strcpy(facts.weapon,"weapon_ak47");facts.item=7;facts.weaponId=2007;facts.clip=3;facts.reserve=2;Carry({7,42});Step(10);For(700);EXPECT(asked==0,"reloads a gun with rounds in it");facts.clip=0;for(int i=0;i<40&&facts.clip==0;i++){For(150);}EXPECT(asked==1&&facts.clip==30,"asked %d times, %d in it",asked,facts.clip);For(900);leftDown=0;Tap(R "trigger/value");EXPECT(leftDown==1,"does not fire after it");
  facts.clip=0;facts.reserve=0;asked=0;For(1500);EXPECT(asked==0,"asks with nothing left");facts.reserve=2;facts.clip=30;For(300);
  printf("== the display\n");SomePlayers();head={0,0,0,1.6f,0};hand[0]={0,0,-.25f,1.05f,-.15f};For(600);
  const auto Panel=[&](int w,int h)->const Lay*{for(auto&l:last)if(l.kind==1&&l.sw==w&&l.r.extent.height==h)return &l;return 0;};
  // short enough for a tap, however slow the machine is
  const auto Quick=[&](const char*k){val[k]=1;Step(1);val[k]=0;Step(4);};
  const auto Corner=[&](const Lay*l,bool right,bool up,const char*what){EXPECT(l,"%s is not there",what);if(!l)return;const auto&q=l->pose.position;const float x=atan2f(q.x-head.x,-(q.z-head.z))*57.3f,y=asinf((q.y-head.y)/sqrtf(powf(q.x-head.x,2)+powf(q.y-head.y,2)+powf(q.z-head.z,2)))*57.3f;printf("%s at %.0f right %.0f up, %.2f wide\n",what,x,y,l->w);EXPECT((right?x>8:x<-8)&&(up?y>4:y<-8)&&fabsf(x)<40,"%s in the wrong corner",what);};
  Corner(Panel(500,214),true,false,"health");EXPECT(!Panel(640,560),"the list is open by itself");EXPECT(!Panel(480,560),"the map, with the arm down");
  Quick(L "a/click");For(200);Corner(Panel(640,560),true,true,"list");if(Panel(640,560))Dump("hud1.pam",Panel(640,560)->sc);
  keys.clear();val[L "a/click"]=1;For(450);EXPECT(KeyDown(VK_TAB),"held, it is no scoreboard");EXPECT(!Panel(640,560),"the list over the scoreboard");val[L "a/click"]=0;For(200);EXPECT(!KeyDown(VK_TAB),"the scoreboard stays");EXPECT(Panel(640,560),"a hold closed the list");
  Quick(L "a/click");For(100);EXPECT(!Panel(640,560),"the list stays");
  printf("== the map on the arm\n");
  // held up as one looks at a watch, then the palm turned up, then a gun before it, then no arm at all
  head={0,-32,0,1.6f,0};WatchArm(-.02f,1.33f,-.34f,40);Step(60);{const Lay*l=Panel(480,560);EXPECT(l,"no map on the arm");if(l){const float d=sqrtf(powf(l->pose.position.x-hand[0].x,2)+powf(l->pose.position.y-hand[0].y,2)+powf(l->pose.position.z-hand[0].z,2));printf("map %.3f from the hand, %.3f wide\n",d,l->w);EXPECT(d>.05f&&d<.22f&&l->w<.1f,"the map is not on the arm");float u[3];const auto&q=l->pose.orientation;AfxVrMath::QuatRotate(q.x,q.y,q.z,q.w,0,.02f,0,u[0],u[1],u[2]);
    // what the eyes see of it: its top straight above its middle
    const XrQuaternionf h=Q(head.yaw,head.pitch);const auto See=[&](float x,float y,float z,float&sx,float&sy){float v[3];AfxVrMath::QuatRotate(-h.x,-h.y,-h.z,h.w,x-head.x,y-head.y,z-head.z,v[0],v[1],v[2]);sx=v[0]/-v[2];sy=v[1]/-v[2];};float ax,ay,bx,by;const auto&p=l->pose.position;See(p.x,p.y,p.z,ax,ay);See(p.x+u[0],p.y+u[1],p.z+u[2],bx,by);printf("up is %.3f %.3f\n",bx-ax,by-ay);EXPECT(by-ay>.02f&&fabsf(bx-ax)<.2f*(by-ay),"the map stands askew");}}
  WatchArm(-.02f,1.33f,-.34f,-140);Step(60);EXPECT(!Panel(480,560),"the map through the arm");
  WatchArm(-.02f,1.33f,-.34f,40);Step(60);EXPECT(Panel(480,560),"the map does not come back");
  {const Pose was=hand[1];hand[1]={60,0,.16f,1.44f,-.20f};Step(8);EXPECT(!Panel(480,560),"the map over the gun");hand[1]=was;Step(8);EXPECT(Panel(480,560),"the map stays away");}
  head={0,0,0,1.6f,0};g_wrung=false;g_leftOff=true;For(2600);Corner(Panel(480,560),false,true,"map");g_leftOff=false;For(400);EXPECT(!Panel(480,560),"the map stays in its corner");
  EXPECT((int)last.size()<=16,"%d layers",(int)last.size());facts.alive=false;facts.health=0;Step(8);EXPECT(!Panel(500,214),"health of a dead player");Corner(Panel(480,560),false,true,"map of a dead player");facts.alive=true;facts.health=100;Step(8);cursorShowing=true;Wait(500);EXPECT(!Panel(500,214),"over a menu");cursorShowing=false;Wait(500);
}
// The first time: it asks to be measured, and keeps what it finds.
static void MeasureRun(){
  printf("== measured\n");head={0,0,.1f,1.72f,.05f};hand[0]={0,0,-.2f,1.1f,-.3f};hand[1]={0,0,.2f,1.1f,-.3f};Wait(500);For(3500);const Lay*m=ByW(1024);printf("%d layers\n",(int)last.size());bool page=false;for(auto&l:last)page|=l.kind==1&&l.sw>900;EXPECT(page,"does not ask to be measured");if(m)Dump("measure0.pam",m->sc);
  // one trigger, or with the arms down, is not enough
  val[R "trigger/value"]=1;For(1200);val[R "trigger/value"]=0;For(100);EXPECT(Ini().find("\neyes=0")!=std::string::npos||Ini().find("eyes=")==std::string::npos,"measured with one trigger");
  hand[0]={90,0,-.70f,1.50f,.02f};hand[1]={-90,0,.90f,1.50f,.02f};For(500);val[L "trigger/value"]=val[R "trigger/value"]=1;For(2500);val.clear();For(300);
  int eyes=0,reach=0;const std::string s=Ini();if(s.find("eyes=")!=std::string::npos)sscanf(s.c_str()+s.find("eyes="),"eyes=%d",&eyes);if(s.find("reach=")!=std::string::npos)sscanf(s.c_str()+s.find("reach="),"reach=%d",&reach);printf("eyes %d cm, reach %d cm\n",eyes,reach);EXPECT(eyes>=168&&eyes<=176,"eyes at %d",eyes);EXPECT(reach>=150&&reach<=190,"reach %d",reach);
}
// ---- shots that start at the barrel
static int g_v[22]; static std::vector<std::pair<int,int>> g_told;      // each pose's last number, and how many shots there were by then
static void Shots(int n){static size_t at;for(int i=0;i<n;i++){World();Step(1);if(at>g_sent.size())at=0;for(;at<g_sent.size();at++)if(!strncmp(g_sent[at].c_str(),"cs2vr_pose",10)){int hand=-1;const size_t p=g_sent[at].rfind(' ');sscanf(g_sent[at].c_str()+p,"%d",&hand);g_told.push_back({hand,leftDown});}}}
static int Pose22(){std::string l;for(auto&s:g_sent)if(!strncmp(s.c_str(),"cs2vr_pose ",11))l=s.substr(11);int n=0;const char*p=l.c_str();while(n<22&&*p){char*e;long x=strtol(p,&e,10);if(e==p)break;g_v[n++]=x;p=e;}while(*p==' ')p++;return *p?99:n;}
static void BarrelRun(const char*which){const bool crash=strstr(which,"crash"),corner=strstr(which,"corner"),two=strstr(which,"pair"),down=strstr(which,"down"),plain=!corner&&!two&&!down;
  if(crash){EXPECT(Told("CS2 crashed last time while your shots started at the barrel")==1,"no word of the crash");EXPECT(Ini().find("gunShots=0")!=std::string::npos,"still on after a crash");EXPECT(GetFileAttributesA("set\\shots-off")==INVALID_FILE_ATTRIBUTES,"the note stays");
    g_adds=g_addsRadio=g_addsRounds=g_addsBarrel=true;g_level="de_nuke";RunFor(5000);EXPECT(Sent("cs2vr_hello 4")==0&&Sent("cs2vr_hello 3")==1,"asks for it all the same");return;}
  printf("== the sign, and before it\n");facts.feetKnown=true;facts.feetZ=0;facts.stillFor=5000;Ak();hand[1]={-6,3,.2f,1.35f,-.35f};hand[0]={0,0,-.3f,1.2f,-.15f};
  g_adds=g_addsRadio=g_addsRounds=g_addsBarrel=true;g_sent.clear();g_heard=0;g_level="de_nuke";RunFor(5000);Built();EXPECT(facts.vrTag&&Sent("cs2vr_hello 4")==1&&Sent("cs2vr_hello 3")==0,"hello");EXPECT(Told("and it knows of shots from the gun")==1,"not in the log");
  const auto Aim=[&]{Run(90);RunFor(900);/* the aim is set right only a while after a shot */const float o=AfxVr_YawOffsetDegrees();XrVector3f e=Meets(15);float y,p;Dir(e,y,p);const bool today=Diff(camYaw,y+o)<.4f&&fabsf(camPitch+p)<.4f,along=Diff(camYaw,hand[1].yaw+o)<.4f&&fabsf(camPitch+hand[1].pitch)<.4f;if(today==along)printf("aim %.2f %.2f, the hand %.2f %.2f, today's %.2f %.2f\n",camYaw-o,-camPitch,hand[1].yaw,hand[1].pitch,y,p);return today&&!along?0:along&&!today?1:-1;};
  EXPECT(Aim()==0,"without the sign the aim is another one");RunFor(1200);int n=Pose22();EXPECT(n==22&&g_v[21]==0,"%d numbers, hand %d",n,g_v[21]);EXPECT(!g_shotsTold.wanted&&!g_shotsTold.along,"CS2's own shots are looked at already");
  // the barrel is ahead of the hand, along the gun, and no further than a rifle is long
  const auto Barrel=[&](int h){const int*m=g_v+(h?15:18),*a=g_v+(h?7:1);float d[3];for(int k=0;k<3;k++)d[k]=(m[k]-a[k])*.1f;const float yw=(hand[h].yaw+AfxVr_YawOffsetDegrees())*M_PI/180,pt=hand[h].pitch*M_PI/180;const float on=(d[0]*cosf(yw)+d[1]*sinf(yw))*cosf(pt)+d[2]*sinf(pt),n2=d[0]*d[0]+d[1]*d[1]+d[2]*d[2],off=sqrtf(fmaxf(0,n2-on*on));printf("barrel %d: %.1f units on, %.1f off the line of the hand\n",h,on,off);return on>3&&on<32&&off<4;};
  if(plain){EXPECT(Barrel(1)&&!g_v[18]&&!g_v[19]&&!g_v[20],"where is the barrel");
  EXPECT(ByW(32),"no crosshair");}
  printf("== from the barrel\n");facts.shotsFromGun=true;EXPECT(Aim()==1,"the aim is not parallel to the barrel");RunFor(1200);n=Pose22();EXPECT(n==22&&g_v[21]==2,"%d numbers, hand %d",n,g_v[21]);EXPECT(g_shotsTold.wanted&&g_shotsTold.along&&g_shotsTold.calm,"CS2's own shots are not told: %d %d %d",g_shotsTold.wanted,g_shotsTold.along,g_shotsTold.calm);
  for(int k=0;k<3;k++)EXPECT(fabsf(g_shotsTold.barrel[k]-g_v[15+k]*.1f)<.3f,"axis %d: %.1f there and %.1f here",k,g_v[15+k]*.1f,g_shotsTold.barrel[k]);
  // the crosshair is on the barrel's own line, seen from anywhere
  const auto Cross=[&](float&along){const Lay*c=ByW(32);if(!c)return 99.f;const float yw=hand[1].yaw*M_PI/180,pt=hand[1].pitch*M_PI/180;const auto&q=c->pose.position;const float d[3]={q.x-hand[1].x,q.y-hand[1].y,q.z-hand[1].z},w[3]={-sinf(yw)*cosf(pt),sinf(pt),-cosf(yw)*cosf(pt)};along=d[0]*w[0]+d[1]*w[1]+d[2]*w[2];return sqrtf(fmaxf(0,d[0]*d[0]+d[1]*d[1]+d[2]*d[2]-along*along));};
  float along=0,off=Cross(along);printf("crosshair %.2f m on, %.3f off the line\n",along,off);EXPECT(off<.12f&&along>9.5f&&along<12,"the crosshair is not where the barrel points");
  if(plain){
  // a shot, however short the pull: first the server hears of the gun, then CS2 of the trigger
  g_told.clear();leftDown=leftUp=0;const int before=Sent("cs2vr_pose");hand[1].x+=.02f;val[R "trigger/value"]=1;Shots(1);val[R "trigger/value"]=0;Shots(6);EXPECT(leftDown==1&&leftUp==1,"a short pull: %d down %d up",leftDown,leftUp);EXPECT(Sent("cs2vr_pose")>before,"nothing told with the shot");
  g_told.clear();leftDown=leftUp=0;RunFor(500);val[R "trigger/value"]=1;Shots(2);EXPECT(!g_told.empty()&&g_told[0].second==0&&g_told[0].first==2,"the shot goes first");DWORD t=GetTickCount();size_t from=g_told.size();while(GetTickCount()-t<1000){hand[1].x+=.0007f;Shots(1);}const int many=(int)(g_told.size()-from);printf("%d poses in a second of firing\n",many);EXPECT(leftDown==1&&leftUp==0,"does not stay down");EXPECT(many<=30,"too many: %d",many);val[R "trigger/value"]=0;Shots(4);hand[1].x=.2f;
  printf("== what is not from the barrel\n");
  facts.scoped=true;EXPECT(Aim()==0,"through a scope the aim is another one");RunFor(1100);Pose22();EXPECT(g_v[21]==0&&!g_shotsTold.along,"scoped, hand %d",g_v[21]);facts.scoped=false;EXPECT(Aim()==1,"not back after a scope");
  strcpy(facts.weapon,"weapon_knife");facts.item=42;facts.weaponId=3042;facts.clip=-1;EXPECT(Aim()==0,"a knife as well");RunFor(1100);n=Pose22();EXPECT(n==22&&!g_v[15]&&!g_v[16]&&!g_v[17]&&g_v[21]==0,"a knife has a barrel: %d, hand %d",g_v[15],g_v[21]);Ak();EXPECT(Aim()==1,"not back after a knife");
  facts.shotsFromGun=false;EXPECT(Aim()==0,"goes on without the sign");RunFor(1100);Pose22();EXPECT(g_v[21]==0&&!g_shotsTold.wanted,"hand %d without the sign",g_v[21]);facts.shotsFromGun=true;EXPECT(Aim()==1,"the sign came back");}
  if(corner){printf("== round a corner, without the game's depth\n");const Pose was=hand[1];hand[1]={0,0,.75f,1.4f,-.2f};Run(40);EXPECT(!ByW(32),"a crosshair for a gun far out");hand[1]={0,0,.1f,1.95f,-.3f};Run(40);EXPECT(!ByW(32),"a crosshair for a gun over the head");hand[1]=was;Run(40);EXPECT(ByW(32),"it does not come back");
  printf("== and with it\n");head.pitch=-50;g_depthKind=1;{DWORD t0=GetTickCount();while(!MirvVrProps::DepthProved()&&GetTickCount()-t0<60000)Run(5);}EXPECT(MirvVrProps::DepthProved()==1,"the floor is not where it is: %d",MirvVrProps::DepthProved());head.pitch=0;g_depthKind=4;hand[1]={0,0,.15f,1.4f,-.4f};
  const auto Hidden=[&](bool want,const char*what){RunFor(700);const bool c=ByW(32);AfxVrBarrel::Found f[2];MirvVrProps::LineSeen(f);printf("%s: %d %.2f, %d %.2f\n",what,f[0].sight,f[0].along,f[1].sight,f[1].along);EXPECT(c!=want,"%s: %s",what,c?"a crosshair":"none");};
  Hidden(false,"in the open");off=Cross(along);printf("crosshair %.2f m on, %.3f off the line\n",along,off);EXPECT(off<.12f&&fabsf(along-4.6f)<.35f,"the wall is 4.6 m from the hand");
  /* the barrel ends two feet before the hand, and the wall is a foot before the eyes */hand[1]={0,0,.3f,1.4f,-.5f};Hidden(false,"to the side, nothing before it");g_corner=.03f;Hidden(true,"round the corner");hand[1]={5,0,-.15f,1.4f,-.5f};Hidden(false,"beside the corner");hand[1]={0,0,.3f,1.4f,-.5f};Hidden(true,"and back");
  // behind it, but the line comes out into the open: still nothing to be told
  hand[1]={35,0,.6f,1.4f,-.5f};Hidden(true,"round the corner, pointed across");
  // seen, and its line goes behind the wall
  g_corner=.25f;hand[1]={-50,0,-.1f,1.4f,-.2f};Hidden(true,"a line that goes behind the wall");g_corner=9;Hidden(false,"and without the wall");g_depthKind=0;}
  if(two){printf("== a pair\n");hand[1]={0,0,.2f,1.35f,-.35f};hand[0]={25,0,-.2f,1.35f,-.35f};strcpy(facts.weapon,"weapon_elite");facts.item=2;facts.weaponId=3002;facts.clip=30;magSize=30;facts.reserve=3;facts.reloadingKnown=true;Carry({2,42});Run(10);Built();RunFor(1200);n=Pose22();EXPECT(g_v[21]==2&&Barrel(0)&&Barrel(1),"hand %d",g_v[21]);
  {struct Ev{double t;int kind;};std::vector<Ev> ev;const float at=camYaw;int seen=leftDown,shots=0,last2=2;facts.shotsFired=0;size_t told;g_told.clear();told=0;double lastShot=-1;bool good=true;
   for(int i=0;i<260;i++){if(i==5)val[L "trigger/value"]=val[R "trigger/value"]=1;if(i==20)val[L "trigger/value"]=val[R "trigger/value"]=0;if(i==120)val[L "trigger/value"]=1;if(i==130)val[L "trigger/value"]=0;
    Shots(1);const double now=GetTickCount()*.001;
    for(;told<g_told.size();told++)if(g_told[told].first!=last2){last2=g_told[told].first;if(lastShot>=0&&now-lastShot<.045){good=false;printf("hand %d told %.3f after a shot\n",last2,now-lastShot);}}
    if(leftUp>=leftDown)facts.shotsFired=0;
    if(leftDown>seen){seen=leftDown;shots++;facts.clip--;facts.shotsFired=1;lastShot=now;const bool left=Diff(camYaw,at+25)<2,right=Diff(camYaw,at)<2;printf("shot %d: aim %.1f, told %d\n",shots,camYaw-at,last2);EXPECT((left&&last2==3)||(right&&last2==2),"shot %d: aim %.1f and hand %d do not fit",shots,camYaw-at,last2);}
    Sleep(6);}
   EXPECT(shots==3,"%d shots",shots);EXPECT(good,"the other hand is told too soon");}}
  if(down){printf("== down for real\n");Ak();hand[1]={0,0,.2f,1.35f,-.35f};hand[0]={0,0,-.3f,1.2f,-.15f};head={0,0,0,1.6f,0};Run(30);keys.clear();keyAt=0;const float high=applied[1][2];EXPECT(!KeyDown(VK_CONTROL),"crouches by itself");
  head.y=1.35f;Run(20);EXPECT(!KeyDown(VK_CONTROL),"a nod is a crouch");head.y=1.05f;Run(3);EXPECT(KeyDown(VK_CONTROL),"does not go down");
  for(int i=0;i<12;i++){g_eyeZ=64-1.5f*(i+1);Run(1);const float low=high-applied[1][2];EXPECT(low>10&&low<.55f*39.37f+2.5f,"at step %d the eyes are %.1f lower",i,low);}Run(20);{const float low=high-applied[1][2];printf("eyes %.1f lower, the head %.1f\n",low,.55f*39.37f);EXPECT(fabsf(low-.55f*39.37f)<1.5f,"the floor came up twice, or not at all: %.1f",low);}
  head.y=1.6f;Run(3);EXPECT(!KeyDown(VK_CONTROL),"stays down");for(int i=0;i<12;i++){g_eyeZ=46+1.5f*(i+1);Run(1);}g_eyeZ=64;Run(30);EXPECT(fabsf(applied[1][2]-high)<.6f,"not as high as before: %.1f",applied[1][2]-high);
  // the button still does what it did
  Duck(1);Run(4);EXPECT(KeyDown(VK_CONTROL),"the button");g_eyeZ=46;Run(20);EXPECT(fabsf(high-applied[1][2]-18)<.6f,"the button lowers by %.1f",high-applied[1][2]);Duck(0);Run(4);EXPECT(!KeyDown(VK_CONTROL),"the button up");g_eyeZ=64;Run(20);
  printf("== switched off in the menu\n");g_sent.clear();g_heard=0;const auto Slow=[](int ms){DWORD t=GetTickCount();while(GetTickCount()-t<(DWORD)ms*2)Run(1);};PressRow(AfxVrSettings::kItemGunShots,Slow);val[L "trackpad/force"]=1;Slow(120);val[L "trackpad/force"]=0;Slow(150);EXPECT(Ini().find("gunShots=0")!=std::string::npos,"not kept");RunFor(6000);EXPECT(Sent("cs2vr_hello 0")==1&&Sent("cs2vr_hello 3")==1&&Sent("cs2vr_hello 4")==0,"hello 0: %d, 3: %d, 4: %d",Sent("cs2vr_hello 0"),Sent("cs2vr_hello 3"),Sent("cs2vr_hello 4"));
  EXPECT(Aim()==0,"the aim stays parallel");}
}
// ---- the practice range
#include "MirvVrRange.h"
static AfxVrRange::Place g_stands;                     // the room, as it was put round the pretend player
static XrVector3f InRange(float x,float y,float z){const float in[3]={x,y,z};float o[3];g_stands.Out(in,o);return{o[0],o[1],o[2]};}
// The hand turned until the crosshair, which is where the barrel points, is on it.
static bool AimAtRange(XrVector3f to){float off=9;for(int k=0;k<14&&off>.012f;k++){Frames(10);const Lay*c=ByW(32);if(!c)return false;const XrVector3f p=c->pose.position;
 const float a=sqrtf((p.x-hand[1].x)*(p.x-hand[1].x)+(p.z-hand[1].z)*(p.z-hand[1].z)),b=sqrtf((to.x-hand[1].x)*(to.x-hand[1].x)+(to.z-hand[1].z)*(to.z-hand[1].z));
 const float y1=atan2f(-(p.x-hand[1].x),-(p.z-hand[1].z)),y2=atan2f(-(to.x-hand[1].x),-(to.z-hand[1].z)),p1=atan2f(p.y-hand[1].y,a),p2=atan2f(to.y-hand[1].y,b);
 hand[1].yaw=AfxVrMath::NormalizeDegrees(hand[1].yaw+(y2-y1)*57.29578f);hand[1].pitch+=(p2-p1)*57.29578f;off=sqrtf((y2-y1)*(y2-y1)+(p2-p1)*(p2-p1))*b;}Frames(25);return off<=.03f;}
static XrVector3f TargetAt(int i){using namespace AfxVrRange;return kBoard==kTargets[i].kind?InRange(kTargets[i].x,kBodyRings,DepthOf(i)):InRange(kTargets[i].x,kHang-kDrop,DepthOf(i));}
struct Landed{int target=-9,points=-1;float along=0,x=0,y=0,z=0;int shots=0;};
static int LogCount(const char*w){int n=0;for(size_t at=0;(at=g_log.find(w,at))!=std::string::npos;at++)n++;return n;}
static Landed Shot(){const size_t from=g_log.size();facts.shotsFired++;facts.clip--;if(facts.clip<=0)facts.clip=30;Frames(8);Landed t;for(size_t at=from;(at=g_log.find("AFXVR: range: weapon",at))!=std::string::npos;at++){t.shots++;const char*p=strstr(g_log.c_str()+at,"target ");sscanf(p,"target %d, %d points, %f m, %f/%f/%f",&t.target,&t.points,&t.along,&t.x,&t.y,&t.z);}return t;}
static int LitNow(){const size_t at=g_log.rfind("AFXVR: range: target ");int i=-1;if(at!=std::string::npos)sscanf(g_log.c_str()+at,"AFXVR: range: target %d is lit",&i);return i;}
static void RangeRun(){using namespace AfxVrRange;printf("== practice range\n");g_quiet=true;
 EXPECT(strstr(g_log.c_str(),"range: open")&&LogCount("range: open")==1,"not open");
 facts.item=7;facts.weaponId=6002;facts.reloadingKnown=true;facts.feetKnown=true;facts.onGround=true;facts.stillFor=5000;Carry({7,4,42});head={0,0,.1f,1.6f,.05f};hand[1]={0,0,.17f,1.38f,-.3f};hand[0]={0,-20,-.25f,1.f,-.1f};
 // the room goes round whoever recenters
 {const Pose was=hand[1];const auto Slow=[](int ms){Wait(ms*2);};PressRow(AfxVrSettings::kItemRecenter,Slow);hand[1]=was;Wait(900);EXPECT(!ByW(1024),"menu stays");}
 g_stands.at[0]=head.x;g_stands.at[1]=g_floorY;g_stands.at[2]=head.z;g_stands.yaw=0;
 for(int i=0;i<kCount;i++){EXPECT(AimAtRange(TargetAt(i)),"cannot aim at %d",i);const Landed t=Shot();EXPECT(1==t.shots&&i==t.target,"at %d: %d shots, on %d at %.2f %.2f %.2f",i,t.shots,t.target,t.x,t.y,t.z);
  if(kBoard==kTargets[i].kind)EXPECT(t.points>=8,"at the middle of %d: %d",i,t.points);Wait(300);}
 // by its log a round is on; walking does nothing
 keys.clear();val2[L "thumbstick"]={0,1};Frames(12);EXPECT(!KeyDown('W')&&!KeyDown('A'),"walks off the range");val2[L "thumbstick"]={0,0};Frames(5);
 Wait(3300);EXPECT(strstr(g_log.c_str(),"range: a round of 10"),"no round");
 int last1=-1;for(int n=0;n<kRoundTargets;n++){const int i=LitNow();EXPECT(i>=0&&i<kStartPlate&&i!=last1,"lit %d after %d",i,last1);last1=i;if(i<0)break;if(n==4){hand[1].pitch=25;Frames(30);const Landed t=Shot();EXPECT(-1==t.target,"a miss hits %d",t.target);}EXPECT(AimAtRange(TargetAt(i)),"cannot aim at %d",i);const Landed t=Shot();EXPECT(i==t.target,"lit %d, hit %d",i,t.target);Frames(4);}
 {const size_t at=g_log.rfind("range: done in ");float s=0;int w=-1;EXPECT(at!=std::string::npos&&2==sscanf(g_log.c_str()+at,"range: done in %f s, %d beside",&s,&w)&&w==1&&s>3&&s<60,"the round: %.1f s, %d beside",s,w);}
 // turned by the stick the room turns the other way round the player, and stays where it is
 {const float was=AfxVr_YawOffsetDegrees();val2[R "thumbstick"]={1,0};Frames(4);val2[R "thumbstick"]={0,0};Frames(20);const float by=AfxVrMath::NormalizeDegrees(AfxVr_YawOffsetDegrees()-was);EXPECT(fabsf(by)>10,"did not turn: %.1f",by);const float h[3]={head.x,0,head.z};g_stands.Turn(-by*(float)M_PI/180,h);
  for(int i:{1,4,6}){EXPECT(AimAtRange(TargetAt(i)),"turned: cannot aim at %d",i);const Landed t=Shot();EXPECT(i==t.target,"turned: at %d, on %d",i,t.target);Wait(200);}}
 // the kick of the shot itself is not in it, that of the ones before is
 {XrVector3f to=InRange(-3.6f,1.9f,-kEnd);EXPECT(AimAtRange(to),"cannot aim at the end");Wait(800);const Landed a=Shot();EXPECT(-1==a.target&&fabsf(a.z+kEnd)<.02f&&fabsf(a.y-1.9f)<.12f,"end: %d at %.2f %.2f %.2f",a.target,a.x,a.y,a.z);
  val[R "trigger/value"]=1;Frames(3);kickPitch=-1.5f;const Landed b=Shot();Wait(120);const Landed c=Shot();val[R "trigger/value"]=0;kickPitch=0;printf("first %.2f, with its own kick %.2f, after it %.2f\n",a.y,b.y,c.y);EXPECT(fabsf(b.y-a.y)<.25f,"its own kick %.2f",b.y-a.y);EXPECT(c.y-a.y>.9f&&c.y-a.y<2.f,"kick of the last: %.2f",c.y-a.y);Wait(900);}
 // a knife shoots nothing, and nothing is heard of a round that is thrown away
 {const int n=LogCount("range: weapon");const int item=facts.item;facts.item=42;strcpy(facts.weapon,"weapon_knife");facts.weaponId=77;Frames(20);facts.shotsFired++;Frames(20);EXPECT(LogCount("range: weapon")==n,"a knife shoots");facts.item=item;strcpy(facts.weapon,"weapon_ak47");facts.weaponId=6002;Wait(400);}
 // three shots at the door behind, and round it comes; a shot does it nothing but make it jump
 {const auto BirdLog=[](const char*w){return LogCount(w);};const Pose was=head;head={180,0,head.x,head.y,head.z};for(int i=0;i<3;i++){EXPECT(AimAtRange(InRange(-2.2f,1.2f,2.6f)),"cannot aim at the door");const Landed t=Shot();EXPECT(-1==t.target,"door: %d",t.target);Wait(200);}
  EXPECT(1==BirdLog("the door, out"),"nobody comes");head=was;const DWORD t=GetTickCount();while(GetTickCount()-t<60000&&!BirdLog("the door, home"))Frame();EXPECT(1==BirdLog("the door, home"),"never home");printf("  %5lu ms round\n",GetTickCount()-t);EXPECT(facts.health==100&&AimAtRange(TargetAt(2))&&2==Shot().target,"the range after it");}
 // dead or on another map there is no range, and alive again there is
 {facts.alive=false;facts.health=0;Wait(300);const int n=LogCount("range: weapon");facts.shotsFired++;Frames(10);facts.alive=true;facts.health=100;Wait(500);EXPECT(LogCount("range: weapon")==n,"shot while dead");EXPECT(AimAtRange(TargetAt(2)),"gone after a death");EXPECT(2==Shot().target,"other place after a death");
  EXPECT(LogCount("range: open")==1,"opened twice");g_level="";cursorShowing=true;facts.valid=false;Wait(300);g_level="de_nuke";cursorShowing=false;facts.valid=true;Wait(600);EXPECT(LogCount("range: closed")==1,"still there on another map");const int m=LogCount("range: weapon");facts.shotsFired++;Frames(10);EXPECT(LogCount("range: weapon")==m,"shoots on another map");keys.clear();val2[L "thumbstick"]={0,1};Frames(6);EXPECT(KeyDown('W'),"cannot walk after the range");val2[L "thumbstick"]={0,0};Frames(3);}
}
// ---- which way the headset comes in: the real OpenXR loader, pretend runtimes and pretend programs
static HANDLE g_program[128];
static void Program(char which,bool on){
  if(!on){if(g_program[(int)which]){TerminateProcess(g_program[(int)which],0);WaitForSingleObject(g_program[(int)which],5000);CloseHandle(g_program[(int)which]);g_program[(int)which]=0;}return;}
  if(g_program[(int)which])return;std::string exe=which=='s'?"vrserver.exe":"OVRServer_x64.exe",from=std::string(getenv("LINK"))+"/asleep.exe";CopyFileA(from.c_str(),exe.c_str(),FALSE);
  STARTUPINFOA si={sizeof(si)};PROCESS_INFORMATION pi={};char line[64];strcpy(line,exe.c_str());EXPECT(CreateProcessA(0,line,0,0,FALSE,0,0,0,&si,&pi),"cannot start %s",exe.c_str());CloseHandle(pi.hThread);g_program[(int)which]=pi.hProcess;}
static std::string Said(){const size_t at=g_log.rfind("AFXVR: headset: ");if(at==std::string::npos)return"";const size_t e=g_log.find('\n',at);return g_log.substr(at+16,e-at-16);}
static bool Until(const char*what,int ms){for(DWORD t=GetTickCount();GetTickCount()-t<(DWORD)ms;)  {Frame();if(Said()==what)return true;}return false;}
#define SAYS(what,ms) {const DWORD t=GetTickCount();const bool ok=Until(what,ms);EXPECT(ok,"wanted \"%s\" and got \"%s\"",what,Said().c_str());printf("  %5lu ms  %s\n",GetTickCount()-t,Said().c_str());}
static bool Picture(){last.clear();Wait(400);return last.size()>0&&MirvVrXr_WantsPasses();}
static void Pull(XrSessionState how){states.push_back(XR_SESSION_STATE_STOPPING);states.push_back(how);}
static int LinkRun(){
  g_link=true;char here[MAX_PATH];GetCurrentDirectoryA(MAX_PATH,here);std::string list;
  for(const char*n:{"steamxr_win64","oculus_openxr_64","virtualdesktop-openxr"}){const std::string at=std::string(here)+"\\"+n;CopyFileA((std::string(getenv("LINK"))+"/runtime.dll").c_str(),(at+".dll").c_str(),FALSE);
   FILE*f=fopen((at+".json").c_str(),"w");fprintf(f,"{\"file_format_version\":\"1.0.0\",\"runtime\":{\"name\":\"%s\",\"library_path\":\".\\\\%s.dll\"}}",n,n);fclose(f);if(n[0]!='v'||getenv("DESKTOP"))list+=(list.empty()?"":"|")+at+".json";}
  SetEnvironmentVariableA("AFXVR_OPENXR_LOADER",(std::string(getenv("LINK"))+"/openxr_loader.dll").c_str());SetEnvironmentVariableA("AFXVR_RUNTIMES",list.c_str());SetEnvironmentVariableA("AFXVR_RUNTIME_ACTIVE",list.substr(0,list.find('|')).c_str());
  g_level="de_dust2";facts.valid=true;facts.team=3;facts.alive=true;facts.health=100;facts.clip=30;strcpy(facts.weapon,"weapon_ak47");
  if(getenv("DESKTOP")){
   printf("== Virtual Desktop, beside Meta's program\n");Program('m',true);g_has['v']=true;SAYS("on, over Virtual Desktop.",9000);EXPECT(Picture(),"no picture");
   printf("== it drops, and the Quest comes in by Link instead\n");g_has['v']=false;Pull(XR_SESSION_STATE_LOSS_PENDING);SAYS("gone. The picture comes back by itself.",3000);g_has['m']=true;SAYS("on, over Quest Link.",12000);EXPECT(Picture(),"no picture");
   Program('m',false);return 0;}
  printf("== CS2 starts first, nothing is connected\n");Program('m',true);SAYS("none yet. Connect it, and the picture comes by itself.",12000);EXPECT(!MirvVrXr_WantsPasses(),"draws for nobody");EXPECT(g_askedOf.find('s')==std::string::npos,"asked SteamVR, which starts it: %s",g_askedOf.c_str());EXPECT(GetFileAttributesA("set\\starting")==INVALID_FILE_ATTRIBUTES,"the mark is there without a picture");
  printf("== then Quest Link\n");g_has['m']=true;SAYS("on, over Quest Link.",6000);EXPECT(Picture(),"no picture");leftDown=0;val[R "trigger/value"]=1;Frames(4);val[R "trigger/value"]=0;Frames(4);EXPECT(leftDown==1,"no hands");EXPECT(GetFileAttributesA("set\\starting")==INVALID_FILE_ATTRIBUTES,"marker left");
  for(int way=0;way<4;way++){const char*const ways[]={"the cable comes out","the runtime says so at a frame","at an event","only ever \"failure\""};printf("== %s\n",ways[way]);
   g_has['m']=false;if(way==0)Pull(XR_SESSION_STATE_LOSS_PENDING);if(way==1)g_lost=true;if(way==2)g_pollLost=true;if(way==3)g_failing=true;
   SAYS("gone. The picture comes back by itself.",9000);EXPECT(!MirvVrXr_WantsPasses(),"still draws two eyes");g_lost=g_pollLost=g_failing=false;Wait(4000);EXPECT(Said()[0]=='g',"%s",Said().c_str());EXPECT(g_instances==0&&scs.empty(),"%d connections and %d pictures left",g_instances,(int)scs.size());
   g_has['m']=true;SAYS("on, over Quest Link.",9000);EXPECT(Picture(),"no picture");leftDown=0;val[R "trigger/value"]=1;Frames(4);val[R "trigger/value"]=0;Frames(4);EXPECT(leftDown==1,"no hands");}
  printf("== the Quest shows only the Meta logo: no picture is taken\n");g_quiet=true;{const DWORD t=GetTickCount();g_refuse=true;while(GetTickCount()-t<14000&&!strstr(g_log.c_str(),"no picture gets through"))Frame();EXPECT(strstr(g_log.c_str(),"no picture gets through"),"left on the logo");printf("  %5lu ms  a new connection\n",GetTickCount()-t);g_refuse=false;Wait(4000);EXPECT(Said()=="on, over Quest Link."&&Picture(),"no picture: %s",Said().c_str());Wait(12000);EXPECT(LogCount("no picture gets through")==1&&Picture(),"again and again");}
  printf("== Meta's link keeps the game waiting\n");g_idle=true;Con("mirv_vr_xr stop");Wait(700);Con("mirv_vr_xr start");SAYS("found over Quest Link.",3000);SAYS("held up by Quest Link.",50000);g_idle=false;states.push_back(XR_SESSION_STATE_READY);SAYS("on, over Quest Link.",3000);EXPECT(Picture(),"no picture");
  printf("== the headset is taken off and put on again\n");states.push_back(XR_SESSION_STATE_STOPPING);states.push_back(XR_SESSION_STATE_IDLE);SAYS("found over Quest Link.",3000);states.push_back(XR_SESSION_STATE_READY);SAYS("on, over Quest Link.",3000);
  printf("== CS2 is closed in the Quest's own menu: left alone\n");Pull(XR_SESSION_STATE_EXITING);SAYS("closed.",3000);Wait(14000);EXPECT(Said()=="closed."&&!MirvVrXr_WantsPasses(),"came back over a player who closed it: %s",Said().c_str());
  printf("== until r is pressed\n");Con("mirv_vr_xr start");SAYS("on, over Quest Link.",3000);
  printf("== or until the headset was away\n");Pull(XR_SESSION_STATE_EXITING);SAYS("closed.",3000);Wait(1500);g_has['m']=false;Wait(8000);g_has['m']=true;SAYS("on, over Quest Link.",9000);
  printf("== the Quest comes back over Steam Link\n");g_has['m']=false;Pull(XR_SESSION_STATE_LOSS_PENDING);SAYS("gone. The picture comes back by itself.",3000);Wait(3000);Program('s',true);g_has['s']=true;SAYS("on, through SteamVR.",9000);EXPECT(Picture(),"no picture");
  printf("== CS2 is closed in SteamVR's menu: left alone\n");Pull(XR_SESSION_STATE_EXITING);SAYS("closed.",3000);Wait(9000);EXPECT(Said()=="closed.","%s",Said().c_str());
  printf("== SteamVR is closed and started again\n");Program('s',false);Wait(4000);Program('s',true);SAYS("on, through SteamVR.",15000);
  printf("== SteamVR is closed, and Quest Link is there\n");Pull(XR_SESSION_STATE_EXITING);Program('s',false);SAYS("closed.",3000);g_has['m']=true;g_askedOf.clear();SAYS("on, over Quest Link.",15000);EXPECT(g_askedOf.find('s')==std::string::npos,"started SteamVR again: %s",g_askedOf.c_str());
  printf("== SteamVR comes up over it and takes the headset\n");states.push_back(XR_SESSION_STATE_VISIBLE);Program('s',true);SAYS("on, through SteamVR.",20000);EXPECT(Picture(),"no picture");
  printf("== SteamVR runs without a headset, and the Quest is on Link\n");g_has['s']=false;g_lost=true;Wait(200);g_lost=false;SAYS("on, over Quest Link.",60000);states.push_back(XR_SESSION_STATE_VISIBLE);{const int had=g_instances;Wait(12000);EXPECT(MirvVrXr_WantsPasses()&&g_instances==had,"taken away again");}states.push_back(XR_SESSION_STATE_FOCUSED);
  printf("== stopped by hand: stays so\n");Con("mirv_vr_xr stop");Wait(6000);EXPECT(!MirvVrXr_WantsPasses(),"came back over a player who stopped it");
  Program('s',false);Program('m',false);return 0;}
int main(int argc,char**argv){bool hands=argc>1;if(argc>1&&!strncmp(argv[1],"with-",5)){g_with=argv[1]+5;if(g_with.back()=='+'){g_with.pop_back();g_withBelt=true;}else hands=false;}bool trouble=argc>1&&!strcmp(argv[1],"trouble"),knife=argc>1&&!strncmp(argv[1],"knife",5);g_plain=argc>1&&strstr(argv[1],"plain");
  setvbuf(stdout,0,_IONBF,0);
  char me[MAX_PATH];GetModuleFileNameA(0,me,MAX_PATH);SetEnvironmentVariableA("AFXVR_OPENXR_LOADER",me);bool scene=argc>1&&!strncmp(argv[1],"scene",5);SetEnvironmentVariableA("AFXVR_MATCH",scene?"0":"1");if(argc>1&&!strcmp(argv[1],"range"))SetEnvironmentVariableA("AFXVR_RANGE","1");SetEnvironmentVariableA("AFXVR_MENU_ROOM",scene?"1":"0");
  CreateDirectoryA("set",0);FILE*mk=fopen("set\\starting","w");fclose(mk);SetEnvironmentVariableA("AFXVR_SETTINGS","set");remove("set\\cs2vr.ini");remove("set\\menu-room");remove("set\\shots-off");if(argc>1&&!strcmp(argv[1],"barrel-crash")){FILE*f=fopen("set\\shots-off","w");fclose(f);}if(scene&&strstr(argv[1],"crash")){FILE*f=fopen("set\\menu-room","w");fclose(f);}{FILE*f=fopen("set\\cs2vr.ini","w");/* a detailed belt takes a tenth of a second a frame without a graphics card */if(!getenv("DETAIL"))fputs("gear=0\n",f);/* whose arms are whose: with CS2's own gun in the hand */if(argc>1&&!strcmp(argv[1],"body"))fputs("vrGun=0\n",f);if(getenv("INI"))fprintf(f,"%s\n",getenv("INI"));if(!(argc>1&&!strcmp(argv[1],"measure")))fputs("measureAsked=1\n",f);if(argc>1&&!strcmp(argv[1],"new"))fputs("autoReload=1\n",f);if(strcmp(argc>1?argv[1]:"","body")&&!getenv("BODY"))fputs("body=0\n",f);if(strcmp(argc>1?argv[1]:"","hold"))fputs("sway=0\n",f);if(argc>1&&!strcmp(argv[1],"rack-off"))fputs("rackWaste=0\n",f);if(!hands||g_plain)fputs(g_plain?"grenadeByHand=0\nknifeSwing=0\n":"belt=0\nhandReload=0\n",f);fclose(f);}
  WNDCLASSA wc={};wc.lpfnWndProc=DefWindowProcA;wc.lpszClassName="x";RegisterClassA(&wc);wnd=CreateWindowA("x","x",WS_POPUP|WS_VISIBLE,0,0,504,560,0,0,0,0);
  DXGI_SWAP_CHAIN_DESC sd={};sd.BufferCount=2;sd.BufferDesc.Width=504;sd.BufferDesc.Height=560;sd.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;sd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;sd.OutputWindow=wnd;sd.SampleDesc.Count=1;sd.Windowed=TRUE;D3D_FEATURE_LEVEL fl;
  HRESULT h=D3D11CreateDeviceAndSwapChain(0,D3D_DRIVER_TYPE_HARDWARE,0,0,0,0,D3D11_SDK_VERSION,&sd,&g_pSwapChain,&g_pDevice,&fl,&ctx);if(FAILED(h)){printf("no d3d %lx\n",h);return 2;}
  D3D11_TEXTURE2D_DESC td={};td.Width=504;td.Height=560;td.MipLevels=1;td.ArraySize=1;td.Format=DXGI_FORMAT_R8G8B8A8_UNORM;td.SampleDesc.Count=1;td.BindFlags=D3D11_BIND_RENDER_TARGET;g_pDevice->CreateTexture2D(&td,0,&target);
  Con("mirv_vr_xr latency low");Con("mirv_vr_xr fps 1");Con("mirv_vr_freelook 1");Con("mirv_vr_xr ui out");Con("mirv_vr_panel on");Con("mirv_vr_pointer post");Con("mirv_vr_aim hand");Con("mirv_vr_calibrate 0");Con("mirv_vr_reset");Con("mirv_vr_panel layout");
  const bool link=argc>1&&!strcmp(argv[1],"link");if(link){SetEnvironmentVariableA("AFXVR_AUTOSTART","1");remove("set\\starting");}
  Frames(3);
  if(link){LinkRun();Program('s',false);Program('m',false);printf("DONE fails=%d\n",g_fail);return g_fail?1:0;}
  printf("== start\n");Con("mirv_vr_xr start");Frames(60);
  EXPECT(ends>40,"menu frames %d",ends);EXPECT(last.size()>=1,"menu quad");EXPECT(GetFileAttributesA("set\\starting")==INVALID_FILE_ATTRIBUTES,"marker left");
  if(argc>1&&!strcmp(argv[1],"measure")){MeasureRun();printf("DONE fails=%d\n",g_fail);return g_fail?1:0;}
  if(scene){SceneRun(strstr(argv[1],"crash"),strstr(argv[1],"never"));printf("DONE fails=%d\n",g_fail);return g_fail?1:0;}
  printf("== map, team menu\n");g_level="de_dust2";facts.valid=true;facts.team=0;cursorShowing=true;Wait(400);
  EXPECT(last.size()&&last[0].kind==0,"no world");for(auto&l:last)printf("  layer %d sw %d\n",l.kind,l.sw);
  if(g_with!="index"){const bool w=g_with[0]=='v';val[L "y/click"]=val[L "trackpad/click"]=1;val2[L "trackpad"]={w?.9f:0,w?0:-.9f};}val[L "b/click"]=1;Frames(3);val.clear();val2.clear();Frames(5);bool j=false;for(auto&s:g_sent)j|=s=="jointeam 3";EXPECT(j,"jointeam");
  facts.team=3;facts.alive=true;facts.health=100;facts.clip=30;strcpy(facts.weapon,"weapon_ak47");cursorShowing=false;Wait(400);
  printf("== playing\n");for(auto&l:last)printf("  layer %d sw %d %.2f %.2f %.2f size %.2f %.2f rect %d %d %d %d\n",l.kind,l.sw,l.pose.position.x,l.pose.position.y,l.pose.position.z,l.w,l.h,l.r.offset.x,l.r.offset.y,l.r.extent.width,l.r.extent.height);
  strcpy(facts.name,"Gr;e\"g");
  if(trouble){Trouble();printf("DONE fails=%d\n",g_fail);return g_fail?1:0;}
  if(argc>1&&!strcmp(argv[1],"bomb")){Bomb();printf("DONE fails=%d\n",g_fail);return g_fail?1:0;}
  if(argc>1&&!strcmp(argv[1],"belt")){Wait(1500);BeltRun();printf("DONE fails=%d\n",g_fail);return g_fail?1:0;}
  if(argc>1&&!strcmp(argv[1],"stage")){StageRun();printf("DONE fails=%d\n",g_fail);return g_fail?1:0;}
  if(argc>1&&!strcmp(argv[1],"body")){Wait(800);BodyRun();printf("DONE fails=%d\n",g_fail);return g_fail?1:0;}
  if(argc>1&&!strcmp(argv[1],"hold")){Wait(800);HoldRun();printf("DONE fails=%d\n",g_fail);return g_fail?1:0;}
  if(argc>1&&!strncmp(argv[1],"rack",4)){Wait(800);RackRun(strstr(argv[1],"off"));printf("DONE fails=%d\n",g_fail);return g_fail?1:0;}
  if(argc>1&&!strncmp(argv[1],"barrel",6)){Wait(800);BarrelRun(argv[1]);printf("DONE fails=%d\n",g_fail);return g_fail?1:0;}
  if(argc>1&&!strcmp(argv[1],"range")){Wait(800);RangeRun();printf("DONE fails=%d\n",g_fail);return g_fail?1:0;}
  if(argc>1&&!strcmp(argv[1],"radio")){Wait(800);RadioRun();printf("DONE fails=%d\n",g_fail);return g_fail?1:0;}
  if(argc>1&&!strncmp(argv[1],"with-",5)){With();printf("DONE fails=%d\n",g_fail);return g_fail?1:0;}
  if(const char*e=getenv("HGUN"))g_only=atoi(e);
  if(argc>1&&!strcmp(argv[1],"pair")){Wait(800);PairRun();printf("DONE fails=%d\n",g_fail);return g_fail?1:0;}
  if(argc>1&&!strcmp(argv[1],"new")){Wait(800);NewRun();printf("DONE fails=%d\n",g_fail);return g_fail?1:0;}
  if(argc>1&&!strcmp(argv[1],"mirror")){Wait(800);MirrorRun();printf("DONE fails=%d\n",g_fail);return g_fail?1:0;}
  if(argc>1&&!strcmp(argv[1],"skin")){Wait(800);SkinRun();printf("DONE fails=%d\n",g_fail);return g_fail?1:0;}
  if(knife){Knife();printf("DONE fails=%d\n",g_fail);return g_fail?1:0;}
  if(hands){Hands();printf("DONE fails=%d\n",g_fail);return g_fail?1:0;}
  // aim
  for(int k=0;k<4;k++){ float ys[]={0,15,-20,5},ps[]={0,10,-15,3};
   for(int i=0;i<120;i++){hand[1].yaw+=(ys[k]-hand[1].yaw)*.15f;hand[1].pitch+=(ps[k]-hand[1].pitch)*.15f;Frame();}
   Frames(60);
   const Lay*c=ByW(32);EXPECT(c,"no crosshair");if(!c)continue;float cy,cp;Dir(c->pose.position,cy,cp);
   // where the hand's line is 15 m out, from the eye
   float r=15,yw=hand[1].yaw*M_PI/180,pt=hand[1].pitch*M_PI/180;XrVector3f e=Meets(r);float ey,ep;Dir(e,ey,ep);
   printf("aim %d: hand %.1f %.1f crosshair %.2f %.2f want %.2f %.2f camera %.2f %.2f offset %.2f gun %.2f %.2f vm %.1f %.1f %.1f fov %.1f\n",k,hand[1].yaw,hand[1].pitch,cy,cp,ey,ep,camYaw,camPitch,AfxVr_YawOffsetDegrees(),onceAngles[1],onceAngles[0],vmOff[0],vmOff[1],vmOff[2],vmFov);
   EXPECT(Diff(cy,ey)<.3f&&fabsf(cp-ep)<.3f,"crosshair off");EXPECT(Diff(camYaw,ey+AfxVr_YawOffsetDegrees())<.3f&&fabsf(camPitch+ep)<.3f,"camera off");
   EXPECT(Diff(onceAngles[1],hand[1].yaw+AfxVr_YawOffsetDegrees())<.6f&&fabsf(onceAngles[0]+hand[1].pitch)<.6f,"gun off");
   EXPECT(fabsf(applied[0][3]-camPitch)<.5f,"pass0");
  }
  // eyes
  {float d[3];for(int k=0;k<3;k++)d[k]=applied[2][k]-applied[1][k];float n=sqrtf(d[0]*d[0]+d[1]*d[1]+d[2]*d[2]);printf("eyes %.2f units apart, yaw %.2f %.2f fov %.1f %.1f; layer fov %.1f..%.1f\n",n,applied[1][4],applied[2][4],applied[1][6],applied[2][6],last[0].fov[0].angleLeft*57.3f,last[0].fov[0].angleRight*57.3f);EXPECT(n>2.2f&&n<2.9f,"eye distance %f",n);
   float ry=applied[1][4]*M_PI/180;float right=d[0]*sinf(ry)-d[1]*cosf(ry);EXPECT(right>2,"eyes swapped %f",right);}
  // head turn does not move the aim
  float before=camYaw;for(int i=0;i<60;i++){head.yaw+=.5f;Frame();}Frames(30);printf("head turned 30, camera moved %.2f, eye yaw %.2f %.2f\n",camYaw-before,applied[1][4],applied[2][4]);EXPECT(Diff(camYaw,before)<2,"aim followed head");
  // walk: forward along the head
  keys.clear();val2[L "thumbstick"]={0,1};Frames(5);printf("keys W%d A%d S%d D%d\n",KeyDown('W'),KeyDown('A'),KeyDown('S'),KeyDown('D'));EXPECT(KeyDown('W'),"walk");val2[L "thumbstick"]={0,0};Frames(5);EXPECT(!KeyDown('W'),"walk stop");
  // fire
  leftDown=leftUp=0;haptics=0;val[R "trigger/value"]=1;Frames(4);facts.shotsFired=1;facts.clip=29;kickPitch=-2;Frames(6);{const Lay*c=ByW(32);float cy,cp;Dir(c->pose.position,cy,cp);printf("fired: down %d up %d buzz %d crosshair pitch %.2f\n",leftDown,leftUp,haptics,cp);}EXPECT(leftDown==1&&leftUp==0,"fire");EXPECT(haptics>0,"no buzz");float hp=applied[1][3];kickPitch=-4;Frames(4);EXPECT(fabsf(applied[1][3]-hp)<.01f,"view kicked");val[R "trigger/value"]=0;kickPitch=0;facts.shotsFired=0;Frames(6);EXPECT(leftUp==1,"release");
  // turn, weapon, reload, slot
  float off=AfxVr_YawOffsetDegrees();val2[R "thumbstick"]={1,0};Frames(5);val2[R "thumbstick"]={0,0};Frames(5);printf("turned %.1f\n",AfxVr_YawOffsetDegrees()-off);EXPECT(Diff(AfxVr_YawOffsetDegrees(),off)>10,"turn");
  wheel=0;val2[R "thumbstick"]={0,1};Frames(5);val2[R "thumbstick"]={0,0};Frames(5);EXPECT(wheel==WHEEL_DELTA,"wheel %d",wheel);
  keys.clear();val[R "thumbstick/click"]=1;Frames(5);val[R "thumbstick/click"]=0;Frames(8);printf("reload keys %d\n",(int)keys.size());EXPECT(keys.size()==2,"reload");
  keys.clear();val[R "thumbstick/click"]=1;Wait(1300);val[R "thumbstick/click"]=0;Frames(8);EXPECT(keys.size()==2&&(keys[0].first=='G'||keys[0].first==-(int)MapVirtualKeyA('G',MAPVK_VK_TO_VSC)),"drop %d",(int)keys.size());
  keys.clear();val2[R "trackpad"]={0,-.8f};val[R "trackpad/force"]=1;Frames(5);val[R "trackpad/force"]=0;Frames(8);EXPECT(keys.size()==2,"slot %d",(int)keys.size());
  keys.clear();val[R "trackpad/force"]=1;Wait(800);val[R "trackpad/force"]=0;Frames(8);EXPECT(keys.size()==4&&IsKey(keys[2].first,'F'),"held pad does not inspect %d",(int)keys.size());
  // jump crouch use
  keys.clear();val[R "a/click"]=1;Duck(1);val[L "trigger/value"]=1;Frames(4);EXPECT(KeyDown(VK_SPACE)&&KeyDown('E')&&KeyDown(VK_CONTROL),"jump/use/crouch");EXPECT(keys.size()==3,"held %d",(int)keys.size());val[R "a/click"]=0;Duck(0);val[L "trigger/value"]=0;Frames(4);EXPECT(keys.size()==6,"rel");keys.clear();val[L "squeeze/force"]=1;Frames(4);val[L "squeeze/force"]=0;Frames(4);EXPECT(keys.empty(),"an empty grip presses something");
  // scoreboard
  val[L "a/click"]=1;For(450);{int full=0;for(auto&l:last)if(l.kind==1&&l.r.extent.height==560)full++;EXPECT(full==1,"scoreboard %d",full);}val[L "a/click"]=0;Frames(3);
  // scope
  facts.scoped=true;strcpy(facts.weapon,"weapon_awp");Frames(60);{const Lay*s=ByW(504);printf("scope: %d layers rect %d %d %d size %.2f\n",(int)last.size(),s?s->r.offset.x:0,s?s->r.offset.y:0,s?s->r.extent.width:0,s?s->w:0);EXPECT(s&&s->w>1.4f&&s->w<1.8f,"scope");EXPECT(!ByW(32),"crosshair in scope");if(s){float cy,cp;Dir(s->pose.position,cy,cp);printf("  at %.1f %.1f\n",cy,cp);}}facts.scoped=false;Frames(10);
  // every kind of gun: a tap is one press, a hold stays down, B is the other fire, and the shot goes where the hand points
  {struct G{const char*n;int clip;bool automatic;float zoom[2];};const G guns[]={{"weapon_glock",20,false},{"weapon_usp_silencer",12,false},{"weapon_revolver",8,false},{"weapon_deagle",7,false},{"weapon_mp9",30,true},{"weapon_ak47",30,true},{"weapon_m4a1_silencer",20,true},{"weapon_aug",30,true,{45,0}},{"weapon_nova",8,false},{"weapon_xm1014",7,true},{"weapon_negev",150,true},{"weapon_awp",5,false,{40,10}},{"weapon_ssg08",10,false,{40,15}},{"weapon_g3sg1",20,true,{40,15}},{"weapon_knife",-1,true},{"weapon_taser",1,false}};
   for(auto&g:guns){strcpy(facts.weapon,g.n);facts.clip=g.clip;facts.shotsFired=0;facts.scoped=false;Frames(8);
    leftDown=leftUp=rightDown=rightUp=0;val[R "trigger/value"]=1;Frames(3);int d=leftDown,u=leftUp;if(g.clip>0)facts.clip--;facts.shotsFired=1;Frames(20);EXPECT(d==1&&u==0&&leftDown==1&&leftUp==0,"%s hold",g.n);
    if(g.automatic&&g.clip>5)for(int i=0;i<4;i++){facts.clip--;facts.shotsFired++;kickPitch-=1;Frames(5);}
    val[R "trigger/value"]=0;kickPitch=0;facts.shotsFired=0;Frames(4);EXPECT(leftUp==1,"%s let go",g.n);
    val[R "b/click"]=1;Frames(3);val[R "b/click"]=0;Frames(3);EXPECT(rightDown==1&&rightUp==1,"%s other fire %d %d",g.n,rightDown,rightUp);
    for(int z=0;z<2;z++){if(z&&!g.zoom[0])break;for(int lv=0;lv<(z?2:1);lv++){if(z&&!g.zoom[lv])break;facts.scoped=z;zoomFov=z?g.zoom[lv]:40;Frames(90);
     float worst=0;for(int k=0;k<3;k++){hand[1].yaw=5+k*9;hand[1].pitch=k*4-6;Frames(70);float r=15,yw=hand[1].yaw*M_PI/180,pt=hand[1].pitch*M_PI/180;XrVector3f e=Meets(r);float ey,ep;Dir(e,ey,ep);float w=fmaxf(Diff(camYaw,ey+AfxVr_YawOffsetDegrees()),fabsf(camPitch+ep));if(w>worst)worst=w;}
     printf("%s%s zoom %.0f: worst miss %.3f deg\n",g.n,z?" scoped":"",z?zoomFov:90,worst);EXPECT(worst<(z?.1f:.15f),"%s misses by %.3f",g.n,worst);
     if(z){const Lay*s=ByW(504);EXPECT(s&&!s->r.offset.x==0,"%s scope picture",g.n);}}}
    facts.scoped=false;}
   zoomFov=40;Frames(60);}
  // grenade
  strcpy(facts.weapon,"weapon_hegrenade");leftDown=leftUp=0;val[R "trigger/value"]=1;Frames(20);{Pose keep=hand[1];for(int i=0;i<8;i++){hand[1].z-=.05f;hand[1].x-=.03f;hand[1].y+=.02f;Frame();}val[R "trigger/value"]=0;float y0=camYaw;int n=0;while(!leftUp&&n<20){hand[1].z-=.04f;Frame();n++;}float swing=atan2f(.03f,.05f)*180/M_PI+AfxVr_YawOffsetDegrees();printf("throw let go after %d frames, camera %.1f, swing %.1f (was %.1f)\n",n,camYaw,swing,y0);EXPECT(leftUp==1&&n<=11,"throw");EXPECT(Diff(camYaw,swing)<6,"throw direction");hand[1]=keep;}Frames(60);strcpy(facts.weapon,"weapon_ak47");
  // our menu
  head.yaw=0;hand[1].yaw=0;hand[1].pitch=0;Frames(60);leftDown=0;keys.clear();val[L "trackpad/force"]=1;Frames(4);val[L "trackpad/force"]=0;Frames(10);{const Lay*m=ByW(1024);EXPECT(m,"menu not shown");for(auto&l:last)printf("  layer %d sw %d\n",l.kind,l.sw);if(m)Dump("menu.pam",m->sc);
   float top=1.6f+.95f/2;auto Aim=[&](float u,float v){float tx=(u-.5f)*.95f,ty=1.6f+(.5f-v)*.95f,tz=-1.15f;hand[1].yaw=atan2f(-(tx-hand[1].x),-(tz-hand[1].z))*180/M_PI;hand[1].pitch=atan2f(ty-hand[1].y,hypotf(tx-hand[1].x,tz-hand[1].z))*180/M_PI;};(void)top;
   auto Click=[&](float u,float v){Aim(u,v);Frames(4);val[R "trigger/value"]=1;Frames(4);val[R "trigger/value"]=0;Frames(4);};
   int hits=0;for(float v=.02f;v<1;v+=.02f)for(float u=.05f;u<1;u+=.1f){auto h=AfxVrSettings::HitMenu(0,u,v);if(h.item==AfxVrSettings::kItemShowFps&&h.direction>0&&!hits){printf("click fps at %.2f %.2f\n",u,v);Click(u,v);hits++;}}
   Wait(1200);EXPECT(ByW(512),"fps counter did not appear");Frames(100);const Lay*fp=ByW(512);if(fp)Dump("fps.pam",fp->sc);m=ByW(1024);if(m)Dump("menu2.pam",m->sc);EXPECT(leftDown==0,"menu press fired the gun");
   hits=0;for(float v=.02f;v<1&&!hits;v+=.02f)for(float u=.05f;u<1&&!hits;u+=.1f){auto h=AfxVrSettings::HitMenu(0,u,v);if(h.tab==AfxVrSettings::kPagePlay){Click(u,v);hits++;}}Frames(10);m=ByW(1024);if(m)Dump("menu3.pam",m->sc);
   hits=0;for(float v=.02f;v<1&&!hits;v+=.02f)for(float u=.05f;u<1&&!hits;u+=.1f){auto h=AfxVrSettings::HitMenu(AfxVrSettings::kPagePlay,u,v);if(h.item==AfxVrSettings::kItemRecenter){Aim(u,v);Frames(4);val[R "trigger/value"]=1;Frames(12);hits++;}}EXPECT(!ByW(1024),"menu still up");EXPECT(leftDown==0,"closing press fired the gun");val[R "trigger/value"]=0;Frames(5);
   leftDown=0;val[R "trigger/value"]=1;Frames(4);EXPECT(leftDown==1,"cannot fire after menu");val[R "trigger/value"]=0;Frames(4);
  }
  // buy menu: one pull, one click
  facts.team=3;leftDown=leftUp=0;cursorShowing=true;Wait(400);{int full=0;for(auto&l:last)if(l.kind==1&&l.r.extent.height==560)full++;EXPECT(full==1,"buy sheet");}cursorShowing=false;Wait(400);
  // dead
  facts.alive=false;facts.health=0;Frames(30);{EXPECT(vmFov==68,"gun while dead");}
  bool ex=false;for(auto&s:g_sent)ex|=s=="exec cs2vr/match";EXPECT(ex||GetTickCount()<0,"match config not run");
  // stop, start again: the hands come back
  printf("== restart\n");facts.alive=true;facts.health=100;MirvVrXr_SessionStop();EXPECT(scs.empty(),"swapchains left");localized.clear();MirvVrXr_SessionStart();Frames(60);EXPECT(last.size()>2,"no picture after restart");leftDown=0;val[R "trigger/value"]=1;Frames(4);EXPECT(leftDown==1,"no hands after restart");val[R "trigger/value"]=0;Frames(4);
  FILE*ini=fopen("set\\cs2vr.ini","r");EXPECT(ini,"settings not saved");if(ini){char b[600];int n=fread(b,1,599,ini);b[n]=0;printf("%s",b);fclose(ini);}
  size_t p=g_log.rfind("graphics card");if(p!=std::string::npos)printf("%s\n",g_log.substr(p>60?p-60:0,140).c_str());
  printf("DONE fails=%d\n",g_fail);return g_fail?1:0;}
