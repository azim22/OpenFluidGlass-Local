// SPDX-License-Identifier: GPL-3.0-only
// Only application-generated textures. No capture/import, hooks, service or registry.
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <array>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <chrono>
using Microsoft::WRL::ComPtr;
namespace owned {
constexpr UINT W=720,H=300;
constexpr DXGI_FORMAT Format=DXGI_FORMAT_R8G8B8A8_UNORM;
using F4=std::array<float,4>;
struct Constants {
 F4 conv[8]{};
 F4 afterglow{},blurBalance{},color{},fallback{};
 F4 fgRect{},fgTex{},fgOptics{},fgLook{},fgRim{},fgFull{},fgClearPane{},fgLimit{},fgDpi{};
};
static_assert(sizeof(Constants)==21*16,"Original BlurPSConstants layout");
struct Optics {
 float ior=1.5f,bezel=26.f,thickness=26.f,strength=1.f,dispersion=.03f;
 float saturation=1.4f,rim=1.f,shine=2.f,angle=-135.f,radius=38.f,clarity=.75f,softness=1.5f;
 bool enabled=true,realistic=true;
};
void check(HRESULT hr,const char* what) {
 if(FAILED(hr)){char msg[160];std::snprintf(msg,sizeof(msg),"%s (0x%08lX)",what,static_cast<unsigned long>(hr));throw std::runtime_error(msg);}
}
// No shader compilation at runtime. Only the three named build outputs next to this executable.
std::filesystem::path executableDirectory(){
 std::wstring p(32768,L'\0');
 DWORD n=GetModuleFileNameW(nullptr,p.data(),static_cast<DWORD>(p.size()));
 if(!n||n>=p.size())throw std::runtime_error("Executable path unavailable");
 p.resize(n);
 return std::filesystem::path(p).parent_path();
}
std::vector<std::uint8_t> loadBytecode(const std::filesystem::path& directory,const wchar_t* filename){
 const auto p=directory/filename;
 const auto fail=[&](const char* why){throw std::runtime_error(std::string(why)+": "+p.filename().string());};
 std::ifstream in(p,std::ios::binary|std::ios::ate);
 if(!in)fail("Missing precompiled shader (rebuild/package all three .cso files)");
 const std::streamoff n=in.tellg();
 // Bound allocation and validate the container before asking D3D11 to create a shader.
 constexpr std::streamoff maxShaderBytes=64LL*1024*1024;
 if(n<32||n>maxShaderBytes)fail("Invalid shader size");
 std::vector<std::uint8_t> bytes(static_cast<std::size_t>(n));
 in.seekg(0);
 if(!in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()))||
    in.peek()!=std::char_traits<char>::eof())fail("Shader file changed or could not be read");
 if(std::memcmp(bytes.data(),"DXBC",4)!=0)fail("Expected precompiled DXBC shader");
 // DXBC header: magic, 16-byte checksum, version, declared byte size, chunk count, chunk offsets.
 auto u32=[&](std::size_t at){
  return std::uint32_t(bytes[at])|(std::uint32_t(bytes[at+1])<<8)|(std::uint32_t(bytes[at+2])<<16)|(std::uint32_t(bytes[at+3])<<24);
 };
 if(u32(24)!=bytes.size())fail("DXBC size mismatch");
 const std::size_t chunks=u32(28);
 if(!chunks||chunks>(bytes.size()-32)/4)fail("Invalid DXBC chunk table");
 const std::size_t headerEnd=32+chunks*4;
 for(std::size_t i=0;i<chunks;++i){
  const std::size_t offset=u32(32+i*4);
  if(offset<headerEnd||offset>bytes.size()-8||u32(offset+4)>bytes.size()-offset-8)
    fail("DXBC chunk exceeds file");
 }
 return bytes;
}
Constants params(const Optics& p){
 Constants c{};c.conv[0][0]=1;c.blurBalance[0]=1;
 c.fgRect={75,85,645,215};c.fgTex={1.f/W,1.f/H,p.radius,p.enabled?1.f:0.f};
 c.fgOptics={p.ior,p.bezel,p.thickness,p.strength};c.fgLook={p.dispersion,p.saturation,0,0};
 float a=p.angle*3.14159265358979323846f/180.f;
 c.fgRim={p.rim,p.shine,a,0};c.fgFull={1.f/W,1.f/H,p.clarity,p.softness};
 c.fgLimit={std::min(160.f,p.thickness*p.strength+16.f),1.f,0,0};
 c.fgDpi={1,p.realistic?1.f:0.f,std::cos(a),std::sin(a)};return c;
}
std::vector<std::uint8_t> stripes(unsigned phase){
 std::vector<std::uint8_t> px(W*H*4);
 for(UINT y=0;y<H;++y)for(UINT x=0;x<W;++x){
  bool line=((x+phase)%28)<9,grid=((y+phase/2)%36)<2;auto i=(y*W+x)*4;
  px[i]=line?230:24;px[i+1]=grid?196:line?80:104;px[i+2]=line?38:216;px[i+3]=255;
 }return px;
}
// Device, source and output stay private and local. No raw source resource or external handle accepted.
// RGBA bytes may be uploaded only from app-owned assets/generated scenes; preview HWND is output-only.
class Renderer {
public:
 explicit Renderer(HWND hwnd=nullptr,bool warp=false){
  if(hwnd){DWORD pid=0;GetWindowThreadProcessId(hwnd,&pid);if(pid!=GetCurrentProcessId())throw std::runtime_error("Preview HWND not ours");}
  D3D_FEATURE_LEVEL requested=D3D_FEATURE_LEVEL_11_0,actual{};
  auto create=[&](D3D_DRIVER_TYPE t){return D3D11CreateDevice(nullptr,t,nullptr,0,&requested,1,D3D11_SDK_VERSION,
    dev.ReleaseAndGetAddressOf(),&actual,ctx.ReleaseAndGetAddressOf());};
  if(warp)check(create(D3D_DRIVER_TYPE_WARP),"WARP device");
  else if(FAILED(create(D3D_DRIVER_TYPE_HARDWARE)))check(create(D3D_DRIVER_TYPE_WARP),"WARP fallback");
  if(actual!=D3D_FEATURE_LEVEL_11_0)throw std::runtime_error("Feature level 11 required");
  D3D11_TEXTURE2D_DESC d{};d.Width=W;d.Height=H;d.MipLevels=1;d.ArraySize=1;d.Format=Format;d.SampleDesc.Count=1;d.Usage=D3D11_USAGE_DEFAULT;
  d.BindFlags=D3D11_BIND_SHADER_RESOURCE; // MiscFlags zero; no sharing.
  check(dev->CreateTexture2D(&d,nullptr,scene.GetAddressOf()),"Private scene");
  check(dev->CreateShaderResourceView(scene.Get(),nullptr,srv.GetAddressOf()),"Private SRV");
  d.BindFlags=D3D11_BIND_RENDER_TARGET;check(dev->CreateTexture2D(&d,nullptr,target.GetAddressOf()),"Private target");
  check(dev->CreateRenderTargetView(target.Get(),nullptr,rtv.GetAddressOf()),"Private RTV");
  D3D11_BUFFER_DESC bd{};bd.ByteWidth=UINT(sizeof(Constants));bd.Usage=D3D11_USAGE_DEFAULT;bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
  check(dev->CreateBuffer(&bd,nullptr,cb.GetAddressOf()),"Constants");
  D3D11_SAMPLER_DESC sd{};sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
  sd.MaxLOD=D3D11_FLOAT32_MAX;sd.MaxAnisotropy=1;sd.ComparisonFunc=D3D11_COMPARISON_NEVER;
  check(dev->CreateSamplerState(&sd,sampler.GetAddressOf()),"Sampler");
  D3D11_BLEND_DESC bl{};auto& b=bl.RenderTarget[0];b.BlendEnable=TRUE;b.SrcBlend=D3D11_BLEND_ONE;b.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;
  b.BlendOp=D3D11_BLEND_OP_ADD;b.SrcBlendAlpha=D3D11_BLEND_ONE;b.DestBlendAlpha=D3D11_BLEND_INV_SRC_ALPHA;b.BlendOpAlpha=D3D11_BLEND_OP_ADD;
  b.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;check(dev->CreateBlendState(&bl,blend.GetAddressOf()),"Premult blend");
  D3D11_RASTERIZER_DESC rs{};rs.FillMode=D3D11_FILL_SOLID;rs.CullMode=D3D11_CULL_NONE;rs.DepthClipEnable=TRUE;rs.ScissorEnable=TRUE;
  check(dev->CreateRasterizerState(&rs,raster.GetAddressOf()),"Rasterizer");
  auto dir=executableDirectory();
  const auto v=loadBytecode(dir,L"owned-vs.cso");
  const auto copy=loadBytecode(dir,L"owned-copy.cso");
  const auto g=loadBytecode(dir,L"owned-glass.cso");
  check(dev->CreateVertexShader(v.data(),v.size(),nullptr,vs.GetAddressOf()),"VS (owned-vs.cso)");
  check(dev->CreatePixelShader(copy.data(),copy.size(),nullptr,copyPS.GetAddressOf()),"Copy PS (owned-copy.cso)");
  check(dev->CreatePixelShader(g.data(),g.size(),nullptr,glassPS.GetAddressOf()),"Original optical PS (owned-glass.cso)");
  if(hwnd){
   ComPtr<IDXGIDevice> dd;check(dev.As(&dd),"DXGI device");
   ComPtr<IDXGIAdapter> ad;check(dd->GetAdapter(ad.GetAddressOf()),"Adapter");
   ComPtr<IDXGIFactory2> f;check(ad->GetParent(IID_PPV_ARGS(f.GetAddressOf())),"Factory");
   DXGI_SWAP_CHAIN_DESC1 s{};s.Width=W;s.Height=H;s.Format=Format;s.SampleDesc.Count=1;s.BufferCount=2;s.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
   s.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;s.Scaling=DXGI_SCALING_STRETCH;s.AlphaMode=DXGI_ALPHA_MODE_IGNORE;
   check(f->CreateSwapChainForHwnd(dev.Get(),hwnd,&s,nullptr,nullptr,swap.GetAddressOf()),"Own swapchain");
   check(f->MakeWindowAssociation(hwnd,DXGI_MWA_NO_ALT_ENTER),"Prevent fullscreen");
  }
 }
 void render(const std::vector<std::uint8_t>& rgba,const Optics& p){
  if(rgba.size()!=W*H*4)throw std::runtime_error("Invalid own RGBA scene");
  ctx->UpdateSubresource(scene.Get(),0,nullptr,rgba.data(),W*4,0);auto c=params(p);
  ctx->UpdateSubresource(cb.Get(),0,nullptr,&c,0,0);
  ID3D11RenderTargetView* out=rtv.Get();ctx->OMSetRenderTargets(1,&out,nullptr);
  D3D11_VIEWPORT vp{0,0,float(W),float(H),0,1};ctx->RSSetViewports(1,&vp);ctx->RSSetState(raster.Get());
  D3D11_RECT full{0,0,LONG(W),LONG(H)},lens{74,84,646,216};ctx->RSSetScissorRects(1,&full);
  ctx->IASetInputLayout(nullptr);ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);ctx->VSSetShader(vs.Get(),nullptr,0);
  ID3D11ShaderResourceView* views[]={srv.Get(),srv.Get()};ctx->PSSetShaderResources(0,2,views);
  ID3D11SamplerState* smp=sampler.Get();ctx->PSSetSamplers(0,1,&smp);
  ID3D11Buffer* constants=cb.Get();ctx->PSSetConstantBuffers(0,1,&constants);
  ctx->OMSetBlendState(nullptr,nullptr,0xffffffffu);ctx->PSSetShader(copyPS.Get(),nullptr,0);ctx->Draw(3,0);
  if(p.enabled){ctx->RSSetScissorRects(1,&lens);ctx->OMSetBlendState(blend.Get(),nullptr,0xffffffffu);ctx->PSSetShader(glassPS.Get(),nullptr,0);ctx->Draw(3,0);}
  ID3D11ShaderResourceView* empty[]={nullptr,nullptr};ctx->PSSetShaderResources(0,2,empty);ctx->OMSetRenderTargets(0,nullptr,nullptr);
 }
 void present(){
  if(!swap)throw std::runtime_error("No preview window");
  ComPtr<ID3D11Texture2D> back;check(swap->GetBuffer(0,IID_PPV_ARGS(back.GetAddressOf())),"Own preview buffer");
  ctx->CopyResource(back.Get(),target.Get());check(swap->Present(1,0),"Present");
 }
 std::vector<std::uint8_t> readOwnTestResult(){
  D3D11_TEXTURE2D_DESC d{};target->GetDesc(&d);d.Usage=D3D11_USAGE_STAGING;d.BindFlags=0;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;d.MiscFlags=0;
  ComPtr<ID3D11Texture2D> stage;check(dev->CreateTexture2D(&d,nullptr,stage.GetAddressOf()),"Own test staging");
  ctx->CopyResource(stage.Get(),target.Get());D3D11_MAPPED_SUBRESOURCE m{};check(ctx->Map(stage.Get(),0,D3D11_MAP_READ,0,&m),"Read synthetic result");
  std::vector<std::uint8_t> px(W*H*4);for(UINT y=0;y<H;++y)std::memcpy(px.data()+y*W*4,static_cast<const uint8_t*>(m.pData)+y*m.RowPitch,W*4);
  ctx->Unmap(stage.Get(),0);return px;
 }
private:
 ComPtr<ID3D11Device> dev;ComPtr<ID3D11DeviceContext> ctx;ComPtr<ID3D11Texture2D> scene,target;
 ComPtr<ID3D11ShaderResourceView> srv;ComPtr<ID3D11RenderTargetView> rtv;ComPtr<ID3D11Buffer> cb;
 ComPtr<ID3D11SamplerState> sampler;ComPtr<ID3D11BlendState> blend;ComPtr<ID3D11RasterizerState> raster;
 ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> copyPS,glassPS;ComPtr<IDXGISwapChain1> swap;
};
int selfTest(){
 Renderer r(nullptr,true);Optics plain;plain.enabled=false;
 Optics p;p.rim=0;p.dispersion=0;p.saturation=1;p.softness=0;p.clarity=1;p.realistic=false;
 auto f=stripes(9);r.render(f,plain);auto a=r.readOwnTestResult();r.render(f,p);auto b=r.readOwnTestResult();
 r.render(stripes(17),p);auto c=r.readOwnTestResult();unsigned changed=0,moved=0,outside=0;
 for(UINT y=0;y<H;++y)for(UINT x=0;x<W;++x){
  auto i=(y*W+x)*4;auto diff=[&](const auto& u,const auto& v){return std::abs(int(u[i])-int(v[i]))>12||std::abs(int(u[i+1])-int(v[i+1]))>12||std::abs(int(u[i+2])-int(v[i+2]))>12;};
  if(x>=90&&x<630&&y>=88&&y<107){changed+=diff(a,b);moved+=diff(b,c);}
  if(x<70||x>650||y<80||y>220)outside+=diff(a,b);
 }
 std::printf("owned stripes: edge=%u moving=%u outside=%u\n",changed,moved,outside);
 return changed>=50&&moved>=50&&outside==0?0:2;
}
// UI thread only. Invalidations re-present the cached private result unless the
// synthetic scene has changed; no capture, polling of windows, or compositor hooks.
bool redrawRequested=true;
LRESULT CALLBACK wndproc(HWND h,UINT m,WPARAM w,LPARAM l){
 if(m==WM_DESTROY){PostQuitMessage(0);return 0;}
 if(m==WM_PAINT){PAINTSTRUCT paint{};BeginPaint(h,&paint);EndPaint(h,&paint);redrawRequested=true;return 0;}
 if(m==WM_SHOWWINDOW||m==WM_SIZE)redrawRequested=true;
 return DefWindowProcW(h,m,w,l);
}
void waitForMessages(DWORD ms){
 const auto result=MsgWaitForMultipleObjectsEx(0,nullptr,ms,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
 if(result==WAIT_FAILED)throw std::runtime_error("Wait for messages failed");
}
int preview(){
 HINSTANCE inst=GetModuleHandleW(nullptr);WNDCLASSW wc{};wc.lpfnWndProc=wndproc;wc.hInstance=inst;wc.lpszClassName=L"OwnedOpticsOnly";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
 if(!RegisterClassW(&wc))throw std::runtime_error("Register preview window");
 RECT rect{0,0,LONG(W),LONG(H)};DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;AdjustWindowRect(&rect,style,FALSE);
 HWND h=CreateWindowExW(0,wc.lpszClassName,L"OpenFluidGlass - app-owned synthetic scene",style,CW_USEDEFAULT,CW_USEDEFAULT,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,inst,nullptr);
 if(!h)throw std::runtime_error("Create preview window");
 Renderer r(h);ShowWindow(h,SW_SHOW);
 const auto start=std::chrono::steady_clock::now();Optics p;
 constexpr auto phaseMs=32;
 bool haveFrame=false;
 unsigned lastPhase=0;
 auto elapsedMs=[&]{return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count();};
 for(;;){
  MSG m{};while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){if(m.message==WM_QUIT)return 0;TranslateMessage(&m);DispatchMessageW(&m);}
  if(IsIconic(h)||IsWindowVisible(h)==0){
   haveFrame=false; // phase can move while hidden; refresh on restore
   waitForMessages(INFINITE); // no polling or rendering while minimized/hidden
   continue;
  }
  const auto now=elapsedMs();
  const auto tick=now/phaseMs;
  const auto phase=static_cast<unsigned>(tick%1008);
  const bool changed=!haveFrame||phase!=lastPhase;
  if(changed){
   r.render(stripes(phase),p);
   haveFrame=true;lastPhase=phase;
  }
  if(changed||redrawRequested){
   redrawRequested=false;
   r.present();
  }
  // Wait until the next distinct animation phase or ordinary window message.
  // If work took longer than a phase, skip missed frames rather than catching up.
  const auto remaining=(tick+1)*phaseMs-elapsedMs();
  waitForMessages(remaining>0?static_cast<DWORD>(remaining):0u);
 }
}
}
int main(int argc,char** argv){try{return argc==2&&std::string(argv[1])=="--self-test"?owned::selfTest():owned::preview();}catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
