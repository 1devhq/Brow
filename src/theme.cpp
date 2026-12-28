#include "brow/app.hpp"
#include <cmath>
#include <stdexcept>
namespace brow {
void Theme::validate() const{
    for(auto c:{background,surface,border,text,muted,accent,danger})
        if(c>0xffffff)throw std::invalid_argument("theme color must be RGB");
    auto range=[](float v,float lo,float hi){return std::isfinite(v)&&v>=lo&&v<=hi;};
    if(!range(radius,0,64)||!range(gap,0,64)||!range(padding,0,64)||
       !range(motion,0,5)||font<8||font>40||!range(control_height,24,128)||
       !range(row_height,16,96)||!range(focus_width,1,6))throw std::invalid_argument("invalid theme metrics");
}
Json Theme::to_json()const{
    Json o(::Json::objectValue);
    o["background"]=background;o["surface"]=surface;o["border"]=border;o["text"]=text;o["muted"]=muted;o["accent"]=accent;o["danger"]=danger;
    o["radius"]=radius;o["gap"]=gap;o["padding"]=padding;o["motion"]=motion;o["font"]=font;
    o["reduced_motion"]=reduced_motion;o["control_height"]=control_height;o["row_height"]=row_height;o["focus_width"]=focus_width;
    return o;
}
Theme Theme::from_json(const Json& o){
    if(!o.isObject())throw std::invalid_argument("theme must be an object");
    Theme t;
    for(const auto& k:o.getMemberNames()){
        const auto& v=o[k];
        auto rgb=[&](){if(v.isString()){
            auto s=v.asString();if(s.size()!=7||s[0]!='#')throw std::invalid_argument("expected #RRGGBB");
            unsigned n=0;for(std::size_t i=1;i<s.size();++i){char c=s[i];unsigned d=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:16;if(d>15)throw std::invalid_argument("invalid hex color");n=n*16+d;}return n;
        }if(!v.isUInt()||v.type()==::Json::realValue||v.asUInt()>0xffffff)throw std::invalid_argument("expected RGB");return v.asUInt();};
        auto metric=[&](){if(!v.isNumeric())throw std::invalid_argument("expected metric");return v.asFloat();};
        if(k=="background")t.background=rgb();else if(k=="surface")t.surface=rgb();else if(k=="border")t.border=rgb();
        else if(k=="text")t.text=rgb();else if(k=="muted")t.muted=rgb();else if(k=="accent")t.accent=rgb();else if(k=="danger")t.danger=rgb();
        else if(k=="radius")t.radius=metric();else if(k=="gap")t.gap=metric();else if(k=="padding")t.padding=metric();else if(k=="motion")t.motion=metric();
        else if(k=="control_height")t.control_height=metric();else if(k=="row_height")t.row_height=metric();else if(k=="focus_width")t.focus_width=metric();
        else if(k=="font"){if(!v.isInt()||v.type()==::Json::realValue)throw std::invalid_argument("expected font integer");t.font=v.asInt();}
        else if(k=="reduced_motion"){if(!v.isBool())throw std::invalid_argument("expected boolean");t.reduced_motion=v.asBool();}
        else throw std::invalid_argument("unknown theme key: "+k);
    }t.validate();return t;
}
}
