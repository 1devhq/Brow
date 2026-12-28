#include "brow/effects.hpp"
#include "brow/text_edit.hpp"
#include <iostream>
using namespace brow;
int main(){
    if(!SDL_Init(0))return 1;
    auto* surface=SDL_CreateSurface(96,64,SDL_PIXELFORMAT_RGBA32);
    auto* r=surface?SDL_CreateSoftwareRenderer(surface):nullptr;int rc=0;
    if(!r)rc=2;
    else try{
        Canvas c(r);Compositor comp(c);Layer source(r,64,64),scratch(r,64,64),output(r,64,64);
        comp.paint(source,[](Canvas& c){c.clear({0,0,0,255});c.rect({32,0,32,64},{255,255,255,255});});
        comp.blur(source,scratch,output,12);
        c.clear({0,0,0,255});comp.composite(output,{0,0,64,64});
        SDL_RenderPresent(r);
        Uint8 a=0,b=0,edge=0,white=0,g=0,bl=0,alpha=0;
        SDL_ReadSurfacePixel(surface,25,30,&a,&g,&bl,&alpha);
        SDL_ReadSurfacePixel(surface,38,30,&b,&g,&bl,&alpha);
        SDL_ReadSurfacePixel(surface,0,0,&edge,&g,&bl,&alpha);
        SDL_ReadSurfacePixel(surface,63,0,&white,&g,&bl,&alpha);
        if(!(a>0&&a<b&&b<255&&edge<8&&white>225))rc=3;
        c.clip({10,10,20,20});comp.paint(source,[](Canvas& c){c.clear({255,0,0,255});});
        SDL_Rect clip{};SDL_GetRenderClipRect(r,&clip);if(clip.x!=10||clip.y!=10||clip.w!=20)rc=4;c.reset_clip();
        auto rtl=c.text_metrics("ABC مرحبا 123",20);
        if(!rtl.has_rtl||rtl.width<=0||rtl.glyph_count==0)rc=5;
        auto av=c.measure("AV",40),separate=c.measure("A",40)+c.measure("V",40);
        if(av>separate+1)rc=6;
        std::string cluster="a\xCC\x81" "b";if(next_grapheme(cluster,0)!=3||previous_grapheme(cluster,3)!=0||grapheme_boundaries(cluster).size()!=3)rc=7;
        std::string emoji="👩‍💻";if(next_grapheme(emoji,0)!=emoji.size())rc=8;
        TextBuffer editor;editor.reset("a\xCC\x81" "b");editor.horizontal(-1,true);
        if(editor.selected_text()!="b")rc=11;editor.erase(true);if(editor.text()!="a\xCC\x81")rc=12;
        editor.undo();if(editor.text()!="a\xCC\x81" "b")rc=13;editor.redo();if(editor.text()!="a\xCC\x81")rc=14;
        editor.reset("one\ntwo");editor.vertical(-1);if(editor.cursor()!=3)rc=15;
        // The software path must report the custom shader as unsupported.
        FragmentProgram p;p.format=SDL_GPU_SHADERFORMAT_SPIRV;p.code={1,2,3,4};try{comp.shade(source,{0,0,64,64},p);rc=9;}catch(const std::runtime_error&){}
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';rc=10;}
    if(r)SDL_DestroyRenderer(r);if(surface)SDL_DestroySurface(surface);SDL_Quit();
    std::cout<<"Layer blur, shaping, grapheme: "<<rc<<'\n';return rc;
}
