#include "brow/ui.hpp"
#include <iostream>
int main(){
    if(!SDL_Init(0))return 1;
    auto* s=SDL_CreateSurface(640,100,SDL_PIXELFORMAT_RGBA32);
    auto* r=s?SDL_CreateSoftwareRenderer(s):nullptr;
    int rc=0;
    if(!r)rc=2;
    else{
        try{
            brow::Canvas c(r);c.clear({10,20,30});
            const std::string text="Brow rendering: a cached glyph atlas";
            if(c.measure(text,20)<=0||c.stats().glyph_uploads!=0||c.stats().atlas_pages!=0)rc=3;
            c.text(5,5,text,20,{245,245,245});
            auto first=c.stats();if(first.glyph_batches!=1||first.glyph_uploads==0||first.glyph_uploads>=text.size()||first.atlas_pages!=1)rc=4;
            c.reset_stats();c.text(5,35,text,20,{245,245,245});auto second=c.stats();
            if(second.glyph_batches!=1||second.glyph_uploads!=0||second.atlas_pages!=1)rc=5;
            auto normal=c.measure(text,20);c.set_pixel_scale(2);c.reset_stats();
            auto scaled=c.measure(text,20);if(scaled<normal*0.9f||scaled>normal*1.1f||c.stats().glyph_uploads)rc=8;
            c.text(5,65,text,20,{245,245,245});if(c.stats().glyph_uploads==0||c.stats().glyph_batches!=1)rc=9;
            SDL_RenderPresent(r);bool ink=false;
            for(int y=5;y<30;++y)for(int x=5;x<630;++x){Uint8 rr=0,g=0,b=0,a=0;if(SDL_ReadSurfacePixel(s,x,y,&rr,&g,&b,&a)&&rr>150)ink=true;}
            if(!ink)rc=6;
        }catch(const std::exception& e){std::cerr<<e.what()<<'\n';rc=7;}
        SDL_DestroyRenderer(r);
    }
    if(s)SDL_DestroySurface(s);SDL_Quit();
    std::cout<<"Atlas rendering: "<<rc<<'\n';return rc;
}
