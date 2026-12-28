#include "brow/ui.hpp"
#include <ft2build.h>
#include FT_FREETYPE_H
#include <hb.h>
#include <hb-ft.h>
#include <fribidi.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <limits>
#else
#include <fontconfig/fontconfig.h>
#endif
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <tuple>
#include <vector>
#include <stdexcept>

namespace brow {
Color mix(Color a,Color b,float t){
    t=std::clamp(t,0.0f,1.0f);auto c=[&](int x,int y){return static_cast<unsigned char>(std::lround(x+(y-x)*t));};
    return {c(a.r,b.r),c(a.g,b.g),c(a.b,b.b),c(a.a,b.a)};
}
bool Motion::advance(float target,float dt,float seconds,bool reduce){
    const float old=value;
    if(reduce||seconds<=0||std::abs(target-value)<0.001f)value=target;
    else value+=(target-value)*(1.0f-std::exp(-std::min(dt,0.1f)*5.0f/seconds));
    return value!=old;
}
namespace {
std::vector<unsigned> decode(std::string_view s){
    std::vector<unsigned> out;out.reserve(s.size());
    for(std::size_t i=0;i<s.size();){
        unsigned c=static_cast<unsigned char>(s[i++]);if(c<128){out.push_back(c);continue;}
        unsigned n=0,v=0,min=0;
        if(c>=0xc2&&c<=0xdf){n=1;v=c&31;min=128;}
        else if(c>=0xe0&&c<=0xef){n=2;v=c&15;min=2048;}
        else if(c>=0xf0&&c<=0xf4){n=3;v=c&7;min=65536;}
        else{out.push_back(0xfffd);continue;}
        bool good=i+n<=s.size();for(unsigned j=0;good&&j<n;++j){unsigned x=static_cast<unsigned char>(s[i+j]);if((x&0xc0)!=0x80)good=false;else v=(v<<6)|(x&63);}
        if(!good||v<min||v>0x10ffff||(v>=0xd800&&v<=0xdfff)){out.push_back(0xfffd);continue;}
        i+=n;out.push_back(v);
    }
    return out;
}
#ifdef _WIN32
// Use the OS font files directly, without requiring Fontconfig on Windows.
std::filesystem::path windows_font(const wchar_t* primary,const wchar_t* fallback){
    wchar_t directory[MAX_PATH+1]{};
    const auto size=GetWindowsDirectoryW(directory,MAX_PATH+1);
    if(!size||size>MAX_PATH)throw std::runtime_error("Windows font directory unavailable.");
    const auto base=std::filesystem::path(directory)/L"Fonts";
    for(const auto* name:{primary,fallback}){
        const auto path=base/name;
        if(std::filesystem::is_regular_file(path))return path;
    }
    throw std::runtime_error("Required Windows font file unavailable.");
}
std::vector<unsigned char> read_font(const std::filesystem::path& path){
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    if(!file)throw std::runtime_error("Cannot open Windows font.");
    const auto size=static_cast<std::streamoff>(file.tellg());
    const auto limit=static_cast<std::streamoff>(64*1024*1024);
    if(size<=0||size>limit||size>std::numeric_limits<FT_Long>::max())
        throw std::runtime_error("Invalid Windows font size.");
    std::vector<unsigned char> bytes(static_cast<std::size_t>(size));
    file.seekg(0);
    if(!file.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size())))
        throw std::runtime_error("Cannot read Windows font.");
    return bytes;
}
#else
std::string match_font(const char*family,bool bold){
    FcPattern* p=FcPatternCreate();FcPatternAddString(p,FC_FAMILY,reinterpret_cast<const FcChar8*>(family));
    FcPatternAddInteger(p,FC_WEIGHT,bold?FC_WEIGHT_BOLD:FC_WEIGHT_REGULAR);
    FcConfigSubstitute(nullptr,p,FcMatchPattern);FcDefaultSubstitute(p);FcResult result;
    FcPattern*m=FcFontMatch(nullptr,p,&result);FcPatternDestroy(p);
    if(!m)throw std::runtime_error("Fontconfig could not find a font.");
    FcChar8* file=nullptr;std::string out;
    if(FcPatternGetString(m,FC_FILE,0,&file)==FcResultMatch)out=reinterpret_cast<const char*>(file);
    FcPatternDestroy(m);if(out.empty())throw std::runtime_error("Font file is unavailable.");return out;
}
#endif
}
struct Canvas::Impl{
    SDL_Renderer* r;
    FT_Library library=nullptr;
    std::vector<FT_Face> faces;
#ifdef _WIN32
    // FT_New_Memory_Face borrows these bytes until FT_Done_Face.
    std::vector<std::vector<unsigned char>> font_bytes;
#endif
    static constexpr int atlas_size=1024,max_pages=4;
    struct Glyph{SDL_Texture* tex=nullptr;int x=0,y=0,w=0,h=0,left=0,top=0;float advance=0;bool rasterized=false;};
    struct Page{SDL_Texture* tex=nullptr;int x=1,y=1,row=0;};
    std::vector<Page> pages;
    RenderStats counts;
    float pixel_scale=1;
    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;
    SDL_Texture* pending=nullptr;
    void flush(){
        if(!vertices.empty()){SDL_RenderGeometry(r,pending,vertices.data(),static_cast<int>(vertices.size()),indices.data(),static_cast<int>(indices.size()));++counts.glyph_batches;vertices.clear();indices.clear();}
        pending=nullptr;
    }
    void reset_atlas(){
        flush();for(auto& p:pages)SDL_DestroyTexture(p.tex);pages.clear();
        for(auto& [key,g]:glyphs){(void)key;g.tex=nullptr;g.rasterized=false;}
    }
    Page* allocate(int w,int h){
        if(w+2>atlas_size||h+2>atlas_size)return nullptr;
        for(auto& p:pages){
            if(p.x+w+1>atlas_size){p.x=1;p.y+=p.row;p.row=0;}
            if(p.y+h+1<=atlas_size)return &p;
        }
        if(pages.size()>=max_pages)reset_atlas();
        auto* tex=SDL_CreateTexture(r,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STATIC,atlas_size,atlas_size);
        if(!tex)return nullptr;
        std::vector<unsigned char> blank(static_cast<std::size_t>(atlas_size)*atlas_size*4,255);
        for(std::size_t i=3;i<blank.size();i+=4)blank[i]=0;
        if(!SDL_UpdateTexture(tex,nullptr,blank.data(),atlas_size*4)){SDL_DestroyTexture(tex);return nullptr;}
        SDL_SetTextureBlendMode(tex,SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(tex,SDL_SCALEMODE_LINEAR);
        pages.push_back({tex});return &pages.back();
    }
    void quad(const Glyph& g,float x,float y,float scale,Color c){
        if(!g.tex)return;
        if(pending!=g.tex||vertices.size()>=16384)flush();
        pending=g.tex;
        float u=g.x/float(atlas_size),v=g.y/float(atlas_size),u2=(g.x+g.w)/float(atlas_size),v2=(g.y+g.h)/float(atlas_size);
        SDL_FColor col{c.r/255.f,c.g/255.f,c.b/255.f,c.a/255.f};
        int i=static_cast<int>(vertices.size());float w=g.w/scale,h=g.h/scale;
        vertices.insert(vertices.end(),{{{x,y},col,{u,v}},{{x+w,y},col,{u2,v}},{{x+w,y+h},col,{u2,v2}},{{x,y+h},col,{u,v2}}});
        indices.insert(indices.end(),{i,i+1,i+2,i,i+2,i+3});
    }
    struct Bitmap {SDL_Texture* tex=nullptr;int w=0,h=0;};
    std::map<std::string,Bitmap> bitmaps;
    std::map<std::tuple<int,int,unsigned>,Glyph> glyphs;
    struct ShapedGlyph{int face;unsigned glyph;float x,y;};
    struct ShapedLine{std::vector<ShapedGlyph> glyphs;float width=0;bool rtl=false;};
    std::map<std::tuple<int,int,std::string>,ShapedLine> shaped;
    std::size_t shaped_glyphs=0;
    int fallback(int base,unsigned cp)const{
        if(FT_Get_Char_Index(faces[base],cp))return base;
        for(std::size_t i=0;i<faces.size();++i)if(FT_Get_Char_Index(faces[i],cp))return static_cast<int>(i);
        return base;
    }
    const ShapedLine& shape(int face,int px,std::string_view text){
        auto first=text.find('\n');if(first!=std::string_view::npos)text=text.substr(0,first);
        // Bound the cost of developer-controlled labels and cache entries.
        text=text.substr(0,std::min<std::size_t>(text.size(),16384));
        auto key=std::make_tuple(face,px,std::string(text));auto found=shaped.find(key);if(found!=shaped.end())return found->second;
        if(shaped.size()>=512||shaped_glyphs>=65536){shaped.clear();shaped_glyphs=0;}
        ShapedLine out;auto cps=decode(text);const auto n=static_cast<int>(cps.size());
        if(n){
            std::vector<FriBidiChar> bidi(cps.begin(),cps.end());
            std::vector<FriBidiStrIndex> logical_to_visual(n);std::vector<FriBidiLevel> levels(n);
            FriBidiParType direction=FRIBIDI_PAR_ON;
            if(!fribidi_log2vis(bidi.data(),n,&direction,nullptr,logical_to_visual.data(),nullptr,levels.data())){
                for(int i=0;i<n;++i){logical_to_visual[i]=i;levels[i]=0;}
            }
            struct Run {int begin,end,face,order;FriBidiLevel level;hb_script_t script;};
            std::vector<Run> runs;
            auto* unicode=hb_unicode_funcs_get_default();
            auto is_neutral=[](hb_script_t s){return s==HB_SCRIPT_COMMON||s==HB_SCRIPT_INHERITED||s==HB_SCRIPT_UNKNOWN;};
            std::vector<hb_script_t> scripts(n);
            for(int i=0;i<n;++i)scripts[i]=hb_unicode_script(unicode,cps[i]);
            // Common/inherited characters adopt adjacent script where possible.
            hb_script_t next=HB_SCRIPT_UNKNOWN;
            for(int i=n-1;i>=0;--i){if(is_neutral(scripts[i])){if(!is_neutral(next))scripts[i]=next;}else next=scripts[i];}
            hb_script_t prev=HB_SCRIPT_UNKNOWN;
            for(int i=0;i<n;++i){if(is_neutral(scripts[i])&&!is_neutral(prev))scripts[i]=prev;else if(!is_neutral(scripts[i]))prev=scripts[i];}
            for(int i=0;i<n;++i){
                int f=fallback(face,cps[i]);
                // A combining mark, variation selector or joiner should stay
                // with its preceding face whenever that face can display it.
                auto cat=hb_unicode_general_category(unicode,cps[i]);
                if(!runs.empty()&&(cat==HB_UNICODE_GENERAL_CATEGORY_NON_SPACING_MARK||cat==HB_UNICODE_GENERAL_CATEGORY_SPACING_MARK||cps[i]==0x200d||cps[i]==0xfe0f)){
                    int prior=runs.back().face;if(FT_Get_Char_Index(faces[prior],cps[i])||cps[i]==0x200d||cps[i]==0xfe0f)f=prior;
                }
                if(!runs.empty()&&runs.back().face==f&&runs.back().level==levels[i]&&runs.back().script==scripts[i]){runs.back().end=i+1;runs.back().order=std::min(runs.back().order,static_cast<int>(logical_to_visual[i]));}
                else runs.push_back({i,i+1,f,static_cast<int>(logical_to_visual[i]),levels[i],scripts[i]});
            }
            std::stable_sort(runs.begin(),runs.end(),[](const Run& a,const Run& b){return a.order<b.order;});
            float pen=0;
            for(auto run:runs){
                auto f=faces[run.face];if(FT_Set_Pixel_Sizes(f,0,px))continue;
                auto* font=hb_ft_font_create_referenced(f);auto* buf=hb_buffer_create();
                hb_buffer_add_codepoints(buf,cps.data(),n,run.begin,run.end-run.begin);
                hb_buffer_set_direction(buf,run.level%2?HB_DIRECTION_RTL:HB_DIRECTION_LTR);
                hb_buffer_set_script(buf,run.script);hb_buffer_guess_segment_properties(buf);
                hb_shape(font,buf,nullptr,0);
                unsigned count=0;auto* infos=hb_buffer_get_glyph_infos(buf,&count);auto* positions=hb_buffer_get_glyph_positions(buf,&count);
                if(run.level%2)out.rtl=true;
                for(unsigned j=0;j<count;++j){
                    out.glyphs.push_back({run.face,infos[j].codepoint,pen+positions[j].x_offset/64.f,positions[j].y_offset/64.f});
                    pen+=positions[j].x_advance/64.f;
                }
                hb_buffer_destroy(buf);hb_font_destroy(font);
            }
            out.width=std::max(0.f,pen);
        }
        shaped_glyphs+=out.glyphs.size();return shaped.emplace(std::move(key),std::move(out)).first->second;
    }
    explicit Impl(SDL_Renderer*renderer):r(renderer){
        if(FT_Init_FreeType(&library))throw std::runtime_error("FreeType init failed.");
        try{
#ifdef _WIN32
            auto load=[&](const std::filesystem::path& path){
                auto bytes=read_font(path);FT_Face face=nullptr;
                if(FT_New_Memory_Face(library,bytes.data(),static_cast<FT_Long>(bytes.size()),0,&face))throw std::runtime_error("FreeType Windows font load failed.");
                font_bytes.push_back(std::move(bytes));faces.push_back(face);
            };
            load(windows_font(L"segoeui.ttf",L"arial.ttf"));load(windows_font(L"segoeuib.ttf",L"arialbd.ttf"));load(windows_font(L"consola.ttf",L"cour.ttf"));
            for(auto name:{L"seguisym.ttf",L"arial.ttf",L"tahoma.ttf",L"msyh.ttc",L"msgothic.ttc",L"nirmala.ttf"})try{load(windows_font(name,name));}catch(const std::exception&){}
#else
            std::vector<std::string> files={match_font("sans-serif",false),match_font("sans-serif",true),match_font("monospace",false)};
            for(auto family:{"Noto Sans Arabic","Noto Sans Hebrew","Noto Sans Devanagari","Noto Sans CJK SC","Noto Sans Symbols 2","DejaVu Sans"}){
                auto file=match_font(family,false);if(std::find(files.begin(),files.end(),file)==files.end())files.push_back(std::move(file));
            }
            for(std::size_t i=0;i<files.size();++i){FT_Face face=nullptr;if(!FT_New_Face(library,files[i].c_str(),0,&face))faces.push_back(face);else if(i<3)throw std::runtime_error("FreeType font load failed.");}
#endif
        }catch(...){for(auto f:faces)if(f)FT_Done_Face(f);FT_Done_FreeType(library);throw;}
        SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_BLEND);
    }
    ~Impl(){reset_atlas();for(auto& [key,b]:bitmaps){(void)key;if(b.tex)SDL_DestroyTexture(b.tex);}for(auto f:faces)if(f)FT_Done_Face(f);if(library)FT_Done_FreeType(library);}
    Glyph& glyph(int face,int px,unsigned cp,bool draw=false){
        const auto key=std::make_tuple(face,px,cp);
        auto it=glyphs.find(key);
        auto f=faces[face];
        if(it==glyphs.end()){
            if(glyphs.size()>=16384){reset_atlas();glyphs.clear();}
            Glyph g;FT_Set_Pixel_Sizes(f,0,px);
            if(!FT_Load_Glyph(f,cp,FT_LOAD_DEFAULT))g.advance=f->glyph->advance.x/64.0f;
            it=glyphs.emplace(key,g).first;
        }
        auto& g=it->second;
        if(!draw||g.rasterized)return g;
        FT_Set_Pixel_Sizes(f,0,px);
        if(!FT_Load_Glyph(f,cp,FT_LOAD_RENDER)){
            auto slot=f->glyph;g.w=static_cast<int>(slot->bitmap.width);g.h=static_cast<int>(slot->bitmap.rows);g.left=slot->bitmap_left;g.top=slot->bitmap_top;
            if(g.w>0&&g.h>0&&slot->bitmap.pixel_mode==FT_PIXEL_MODE_GRAY){
                auto* p=allocate(g.w,g.h);
                if(p){
                    std::vector<unsigned char> rgba(static_cast<std::size_t>(g.w)*g.h*4,255);
                    for(int y=0;y<g.h;++y)for(int x=0;x<g.w;++x){
                        const auto* row=slot->bitmap.buffer+(slot->bitmap.pitch>=0?y:(g.h-1-y))*std::abs(slot->bitmap.pitch);
                        rgba[(static_cast<std::size_t>(y)*g.w+x)*4+3]=row[x];
                    }
                    SDL_Rect region{p->x,p->y,g.w,g.h};
                    // Flush queued draws before modifying the same texture.
                    if(pending==p->tex)flush();
                    if(SDL_UpdateTexture(p->tex,&region,rgba.data(),g.w*4)){
                        g.tex=p->tex;g.x=p->x;g.y=p->y;++counts.glyph_uploads;
                        p->x+=g.w+2;p->row=std::max(p->row,g.h+2);
                    }
                }
            }
        }
        g.rasterized=true;return g;
    }
};
Canvas::Canvas(SDL_Renderer*r):impl_(std::make_unique<Impl>(r)){}
Canvas::~Canvas()=default;
float Canvas::pixel_scale()const{return impl_->pixel_scale;}
SDL_Renderer* Canvas::native_renderer()const{return impl_->r;}
void Canvas::set_pixel_scale(float scale){if(std::isfinite(scale))impl_->pixel_scale=std::clamp(scale,1.f,4.f);}
void Canvas::sync_pixel_scale(int w,int h){
    int dw=0,dh=0;if(w>0&&h>0&&SDL_GetRenderOutputSize(impl_->r,&dw,&dh))set_pixel_scale(std::min(dw/static_cast<float>(w),dh/static_cast<float>(h)));
}
RenderStats Canvas::stats()const{auto out=impl_->counts;out.atlas_pages=static_cast<unsigned>(impl_->pages.size());return out;}
void Canvas::reset_stats(){impl_->counts={};}
void Canvas::clear(Color c){SDL_SetRenderDrawColor(impl_->r,c.r,c.g,c.b,c.a);SDL_RenderClear(impl_->r);}
void Canvas::rect(Rect a,Color c){if(a.w<=0||a.h<=0)return;SDL_SetRenderDrawColor(impl_->r,c.r,c.g,c.b,c.a);SDL_FRect r{a.x,a.y,a.w,a.h};SDL_RenderFillRect(impl_->r,&r);}
void Canvas::rounded(Rect b,float radius,Color c){
    if(b.w<=0||b.h<=0)return;
    radius=std::clamp(radius,0.0f,std::min(b.w,b.h)*0.5f);if(radius<0.5f){rect(b,c);return;}
    constexpr int seg=10;constexpr float pi=3.14159265358979323846f;constexpr int count=4*(seg+1);
    std::array<SDL_Vertex,1+2*count> vertices{};std::array<int,count*9> indices{};
    const SDL_FColor color{c.r/255.f,c.g/255.f,c.b/255.f,c.a/255.f};auto transparent=color;transparent.a=0;
    vertices[0]={{b.x+b.w/2,b.y+b.h/2},color,{0,0}};
    const float centers[4][2]={{b.x+b.w-radius,b.y+radius},{b.x+b.w-radius,b.y+b.h-radius},{b.x+radius,b.y+b.h-radius},{b.x+radius,b.y+radius}};
    static const auto arc=[](){std::array<SDL_FPoint,count> points{};for(int k=0;k<4;++k)for(int j=0;j<=seg;++j){float theta=-pi/2+k*pi/2+j*pi/(2*seg);points[k*(seg+1)+j]={std::cos(theta),std::sin(theta)};}return points;}();
    // One physical pixel of coverage inside the requested bounds, preserving
    // the existing painter order and using a single geometry submission.
    const float aa=std::min({1.f/impl_->pixel_scale,radius*0.45f,b.w*0.25f,b.h*0.25f});
    int n=0;
    for(int k=0;k<4;++k)for(int j=0;j<=seg;++j){
        auto a=arc[n];vertices[1+n]={{centers[k][0]+a.x*(radius-aa),centers[k][1]+a.y*(radius-aa)},color,{0,0}};
        vertices[1+count+n]={{centers[k][0]+a.x*radius,centers[k][1]+a.y*radius},transparent,{0,0}};++n;
    }
    for(int k=0;k<count;++k){int i=1+k,j=1+(k+1)%count,u=i+count,v=j+count,at=k*9;
        indices[at]=0;indices[at+1]=i;indices[at+2]=j;
        indices[at+3]=i;indices[at+4]=u;indices[at+5]=v;
        indices[at+6]=i;indices[at+7]=v;indices[at+8]=j;
    }
    ++impl_->counts.geometry_calls;SDL_RenderGeometry(impl_->r,nullptr,vertices.data(),static_cast<int>(vertices.size()),indices.data(),static_cast<int>(indices.size()));
}
void Canvas::outline(Rect a,float r,Color border,Color fill,float t){rounded(a,r,border);rounded({a.x+t,a.y+t,a.w-2*t,a.h-2*t},std::max(0.f,r-t),fill);}
void Canvas::line(float x1,float y1,float x2,float y2,Color c){SDL_SetRenderDrawColor(impl_->r,c.r,c.g,c.b,c.a);SDL_RenderLine(impl_->r,x1,y1,x2,y2);}
void Canvas::stroke(float x1,float y1,float x2,float y2,float thickness,Color c){
    if(!(thickness>0)||!std::isfinite(thickness))return;
    const float radius=thickness*0.5f,dx=x2-x1,dy=y2-y1,len=std::hypot(dx,dy);
    if(!std::isfinite(len))return;
    if(len>0.001f){
        const float nx=-dy/len*radius,ny=dx/len*radius;
        const SDL_FColor col{c.r/255.f,c.g/255.f,c.b/255.f,c.a/255.f};
        const SDL_Vertex vertices[]={
            {{x1+nx,y1+ny},col,{0,0}},{{x2+nx,y2+ny},col,{0,0}},
            {{x2-nx,y2-ny},col,{0,0}},{{x1-nx,y1-ny},col,{0,0}}};
        const int indices[]={0,1,2,0,2,3};
        ++impl_->counts.geometry_calls;SDL_RenderGeometry(impl_->r,nullptr,vertices,4,indices,6);
    }
    rounded({x1-radius,y1-radius,thickness,thickness},radius,c);
    rounded({x2-radius,y2-radius,thickness,thickness},radius,c);
}
void Canvas::text(float x,float y,std::string_view s,int px,Color col,bool bold,bool mono){
    int f=mono?2:(bold?1:0);px=std::clamp(px,8,100);
    const int raster_px=static_cast<int>(std::lround(px*impl_->pixel_scale));
    const float scale=raster_px/static_cast<float>(px);
    const auto& line=impl_->shape(f,raster_px,s);
    for(const auto& item:line.glyphs)impl_->glyph(item.face,raster_px,item.glyph,true);
    for(const auto& item:line.glyphs){auto& g=impl_->glyph(item.face,raster_px,item.glyph,true);impl_->quad(g,x+(item.x+g.left)/scale,y+px-(item.y+g.top)/scale,scale,col);}
    impl_->flush();
}
TextMetrics Canvas::text_metrics(std::string_view s,int px,bool bold,bool mono){
    const int f=mono?2:(bold?1:0);px=std::clamp(px,8,100);
    const int raster_px=static_cast<int>(std::lround(px*impl_->pixel_scale));const float scale=raster_px/static_cast<float>(px);
    const auto& line=impl_->shape(f,raster_px,s);return {line.width/scale,line.glyphs.size(),line.rtl};
}
float Canvas::measure(std::string_view s,int px,bool bold,bool mono){return text_metrics(s,px,bold,mono).width;}

bool Canvas::image(Rect r,std::string_view path){
    if(r.w<=0||r.h<=0)return false;
    auto key=std::string(path);auto it=impl_->bitmaps.find(key);
    if(it==impl_->bitmaps.end()){
        if(impl_->bitmaps.size()>=32){for(auto& [k,b]:impl_->bitmaps){(void)k;if(b.tex)SDL_DestroyTexture(b.tex);}impl_->bitmaps.clear();}
        Impl::Bitmap b;
        if(auto* s=SDL_LoadBMP(key.c_str())){
            if(s->w>0&&s->h>0&&s->w<=4096&&s->h<=4096){b.w=s->w;b.h=s->h;b.tex=SDL_CreateTextureFromSurface(impl_->r,s);}
            SDL_DestroySurface(s);
        }
        it=impl_->bitmaps.emplace(std::move(key),b).first;
    }
    const auto& b=it->second;if(!b.tex)return false;
    float scale=std::min(r.w/b.w,r.h/b.h),w=b.w*scale,h=b.h*scale;
    SDL_FRect dst{r.x+(r.w-w)/2,r.y+(r.h-h)/2,w,h};return SDL_RenderTexture(impl_->r,b.tex,nullptr,&dst);
}
void Canvas::clip(Rect r){SDL_Rect c{static_cast<int>(r.x),static_cast<int>(r.y),static_cast<int>(r.w),static_cast<int>(r.h)};SDL_SetRenderClipRect(impl_->r,&c);}
void Canvas::reset_clip(){SDL_SetRenderClipRect(impl_->r,nullptr);}
}
