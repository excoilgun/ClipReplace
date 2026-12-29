#include "rich_transform.h"
#include <algorithm>
#include <cctype>
#include <climits>
#include <cstdlib>
#include <limits>
#include <initializer_list>
#include <string_view>
#include <vector>

namespace triplecopy {
namespace {
struct TextRun {
    std::size_t begin, end;
    std::wstring before, after;
};

bool AppendCodepoint(std::wstring& out, unsigned cp) {
    if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
#if WCHAR_MAX <= 0xFFFF
    if (cp > 0xFFFF) { cp -= 0x10000; out.push_back(static_cast<wchar_t>(0xD800 + (cp >> 10))); out.push_back(static_cast<wchar_t>(0xDC00 + (cp & 0x3FF))); return true; }
#endif
    out.push_back(static_cast<wchar_t>(cp));
    return true;
}

bool DecodeUtf8(std::string_view s, std::wstring& out) {
    for (std::size_t i = 0; i < s.size();) {
        unsigned a = static_cast<unsigned char>(s[i++]);
        unsigned cp = a, n = 0, min = 0;
        if (a < 0x80) {}
        else if (a >= 0xC2 && a <= 0xDF) { cp = a & 31; n = 1; min = 0x80; }
        else if (a >= 0xE0 && a <= 0xEF) { cp = a & 15; n = 2; min = 0x800; }
        else if (a >= 0xF0 && a <= 0xF4) { cp = a & 7; n = 3; min = 0x10000; }
        else return false;
        if (n > s.size() - i) return false;
        for (unsigned j = 0; j < n; ++j) {
            unsigned b = static_cast<unsigned char>(s[i++]);
            if ((b & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (b & 63);
        }
        if (cp < min || !AppendCodepoint(out, cp)) return false;
    }
    return true;
}

bool EncodeHtml(std::wstring_view s, std::string& out) {
    for (std::size_t i = 0; i < s.size(); ++i) {
        unsigned cp = static_cast<unsigned>(s[i]);
#if WCHAR_MAX <= 0xFFFF
        if (cp >= 0xD800 && cp <= 0xDBFF) {
            if (i + 1 == s.size()) return false;
            unsigned lo = static_cast<unsigned>(s[++i]); if (lo < 0xDC00 || lo > 0xDFFF) return false;
            cp = 0x10000 + ((cp - 0xD800) << 10) + lo - 0xDC00;
        }
#endif
        if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
        if (cp == '&') out += "&amp;";
        else if (cp == '<') out += "&lt;";
        else if (cp == '>') out += "&gt;";
        else if (cp == 0xA0) out += "&nbsp;";
        else if (cp < 0x80) out.push_back(static_cast<char>(cp));
        else if (cp < 0x800) { out.push_back(static_cast<char>(0xC0 | (cp >> 6))); out.push_back(static_cast<char>(0x80 | (cp & 63))); }
        else if (cp < 0x10000) { out.push_back(static_cast<char>(0xE0 | (cp >> 12))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 63))); out.push_back(static_cast<char>(0x80 | (cp & 63))); }
        else { out.push_back(static_cast<char>(0xF0 | (cp >> 18))); out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 63))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 63))); out.push_back(static_cast<char>(0x80 | (cp & 63))); }
    }
    return true;
}

unsigned Entity(std::string_view e) {
    if (!e.empty() && e[0] == '#') {
        unsigned base = 10, cp = 0; std::size_t i = 1;
        if (i < e.size() && (e[i] == 'x' || e[i] == 'X')) { base = 16; ++i; }
        if (i == e.size()) return 0;
        for (; i < e.size(); ++i) { unsigned d = e[i] >= '0' && e[i] <= '9' ? e[i]-'0' : e[i] >= 'a' && e[i] <= 'f' ? e[i]-'a'+10 : e[i] >= 'A' && e[i] <= 'F' ? e[i]-'A'+10 : 100; if (d >= base || cp > 0x10FFFF/base) return 0; cp = cp*base+d; }
        return cp;
    }
    struct Named { const char* name; unsigned code; };
    static constexpr Named named[] = {{"amp",38},{"lt",60},{"gt",62},{"quot",34},{"apos",39},{"nbsp",160},{"iexcl",161},{"iquest",191},{"laquo",171},{"raquo",187},{"ordf",170},{"ordm",186},{"ndash",0x2013},{"mdash",0x2014},{"lsquo",0x2018},{"rsquo",0x2019},{"ldquo",0x201C},{"rdquo",0x201D},{"hellip",0x2026},{"copy",169},{"reg",174},{"trade",0x2122},{"euro",0x20AC},{"Agrave",192},{"Aacute",193},{"Acirc",194},{"Atilde",195},{"Auml",196},{"Aring",197},{"AElig",198},{"Ccedil",199},{"Egrave",200},{"Eacute",201},{"Ecirc",202},{"Euml",203},{"Igrave",204},{"Iacute",205},{"Icirc",206},{"Iuml",207},{"ETH",208},{"Ntilde",209},{"Ograve",210},{"Oacute",211},{"Ocirc",212},{"Otilde",213},{"Ouml",214},{"Oslash",216},{"Ugrave",217},{"Uacute",218},{"Ucirc",219},{"Uuml",220},{"Yacute",221},{"THORN",222},{"szlig",223},{"agrave",224},{"aacute",225},{"acirc",226},{"atilde",227},{"auml",228},{"aring",229},{"aelig",230},{"ccedil",231},{"egrave",232},{"eacute",233},{"ecirc",234},{"euml",235},{"igrave",236},{"iacute",237},{"icirc",238},{"iuml",239},{"eth",240},{"ntilde",241},{"ograve",242},{"oacute",243},{"ocirc",244},{"otilde",245},{"ouml",246},{"oslash",248},{"ugrave",249},{"uacute",250},{"ucirc",251},{"uuml",252},{"yacute",253},{"thorn",254},{"yuml",255},{"OElig",0x152},{"oelig",0x153}};
    for (const auto& n : named) if (e == n.name) return n.code;
    return 0;
}

bool DecodeHtml(std::string_view s, std::wstring& out) {
    std::size_t pos = 0;
    while (pos < s.size()) {
        auto a = s.find('&', pos);
        if (a == std::string_view::npos) return DecodeUtf8(s.substr(pos), out);
        if (!DecodeUtf8(s.substr(pos, a-pos), out)) return false;
        auto b = s.find(';', a+1);
        if (b == std::string_view::npos || b-a > 32) return false;
        unsigned cp = Entity(s.substr(a+1,b-a-1));
        if (!AppendCodepoint(out, cp)) return false;
        pos = b+1;
    }
    return true;
}

void TransformRuns(std::vector<TextRun>& runs, std::size_t first,
                   const TransformOptions& opts, const Replacements& replacements) {
    std::wstring in;
    std::vector<std::size_t> owner;
    for (std::size_t i=first;i<runs.size();++i) {
        in += runs[i].before;
        owner.insert(owner.end(), runs[i].before.size(), i);
        runs[i].after.clear();
    }
    std::vector<std::size_t> origins;
    auto out = TransformTextMapped(in, opts, replacements, &origins);
    for (std::size_t i=0;i<out.size();++i) runs[owner[origins[i]]].after += out[i];
}

bool InList(std::string_view value, std::initializer_list<std::string_view> list) {
    return std::find(list.begin(), list.end(), value) != list.end();
}

std::string Lower(std::string s) {
    for(auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool HtmlRuns(std::string_view fragment, const TransformOptions& opts,
              const Replacements& replacements, std::vector<TextRun>& runs) {
    std::size_t first=0;
    auto flush=[&]{ TransformRuns(runs,first,opts,replacements); first=runs.size(); };
    for (std::size_t i=0;i<fragment.size();) {
        if (fragment[i]=='<') {
            if (fragment.substr(i,4)=="<!--") { auto e=fragment.find("-->",i+4); if(e==std::string_view::npos)return false;i=e+3;continue; }
            std::size_t j=i+1; char quote=0;
            for(;j<fragment.size();++j) { char c=fragment[j];if(quote){if(c==quote)quote=0;}else if(c=='\''||c=='"')quote=c;else if(c=='>')break; }
            if(j==fragment.size())return false;
            std::size_t t=i+1;if(t<j&&fragment[t]=='/')++t;std::size_t e=t;while(e<j&&(std::isalnum(static_cast<unsigned char>(fragment[e]))||fragment[e]=='-'||fragment[e]==':'))++e;
            auto name=Lower(std::string(fragment.substr(t,e-t)));
            if(name.empty())return false;
            if(InList(name,{"script","style","textarea","title","svg","math","object","embed","iframe","input","select","button","video","audio"}))return false;
            if(InList(name,{"br","p","div","li","ul","ol","tr","td","th","table","tbody","thead","tfoot","pre","h1","h2","h3","h4","h5","h6","hr","blockquote","section","article","dl","dt","dd"}))flush();
            i=j+1;
        } else {
            auto j=fragment.find('<',i);if(j==std::string_view::npos)j=fragment.size();
            TextRun r{i,j,{}, {}};if(!DecodeHtml(fragment.substr(i,j-i),r.before))return false;
            runs.push_back(std::move(r));i=j;
        }
    }
    flush();return true;
}

struct HeaderField {std::size_t at=0,width=0,value=0;};
bool Field(const std::string& s,std::string_view key,std::size_t max,HeaderField& f) {
    std::size_t i=0;
    while(i<max){auto end=s.find('\n',i); if(end==std::string::npos||end>=max)end=max;
        if(std::string_view(s).substr(i,key.size())==key){std::size_t j=i+key.size();while(j<end&&s[j]==' ')++j;f.at=j;std::size_t v=0;while(j<end&&s[j]>='0'&&s[j]<='9'){unsigned d=s[j++]-'0';if(v>(std::numeric_limits<std::size_t>::max()-d)/10)return false;v=v*10+d;}f.width=j-f.at;f.value=v; if(!f.width)return false;while(j<end&&(s[j]=='\r'||s[j]==' '))++j;return j==end;}i=end+1;}
    return false;
}
bool SetField(std::string& s,const HeaderField& f,std::size_t v){auto d=std::to_string(v);if(d.size()>f.width)return false;s.replace(f.at,f.width,std::string(f.width-d.size(),'0')+d);return true;}

} // namespace

bool RewriteHtmlClipboard(const std::string& input,const TransformOptions& opts,const Replacements& replacements,std::string& output){
    HeaderField h0,h1,f0,f1,sel0,sel1;
    const auto head=std::min<std::size_t>(input.size(),16384);
    if(!Field(input,"StartHTML:",head,h0)||!Field(input,"EndHTML:",head,h1)||!Field(input,"StartFragment:",head,f0)||!Field(input,"EndFragment:",head,f1))return false;
    if(!(h0.value<=f0.value&&f0.value<=f1.value&&f1.value<=h1.value&&h1.value<=input.size()))return false;
    for(auto* f:{&h0,&h1,&f0,&f1})if(f->at+f->width>h0.value)return false;
    bool haveSel0=Field(input,"StartSelection:",h0.value,sel0),haveSel1=Field(input,"EndSelection:",h0.value,sel1);
    // Do not leave invalid/negative selection offsets behind.
    const std::string_view header(input.data(),h0.value);
    if((header.find("StartSelection:")!=std::string_view::npos&&!haveSel0)||(header.find("EndSelection:")!=std::string_view::npos&&!haveSel1))return false;
    if(haveSel0!=haveSel1)return false;
    if(haveSel0&&(sel0.value!=f0.value||sel1.value!=f1.value))return false;
    std::string_view frag(input.data()+f0.value,f1.value-f0.value);
    std::vector<TextRun> runs;if(!HtmlRuns(frag,opts,replacements,runs))return false;
    std::string changed;std::size_t pos=0;
    for(const auto& r:runs){changed.append(frag.substr(pos,r.begin-pos));if(r.before==r.after)changed.append(frag.substr(r.begin,r.end-r.begin));else if(!EncodeHtml(r.after,changed))return false;pos=r.end;}
    changed.append(frag.substr(pos));
    output=input.substr(0,f0.value)+changed+input.substr(f1.value);
    const auto newEnd=f0.value+changed.size();const auto newHtmlEnd=newEnd+(h1.value-f1.value);
    return SetField(output,f1,newEnd)&&SetField(output,h1,newHtmlEnd)&&(!haveSel1||SetField(output,sel1,newEnd));
}

namespace {
struct Spans {
    unsigned rows = 1, cols = 1, span = 1;
    bool hasRows = false, hasCols = false, hasSpan = false;
};

bool PositiveSpan(std::string_view value, unsigned limit, unsigned& out) {
    if (value.empty()) return false;
    unsigned n = 0;
    for(char c : value) {
        if(c<'0'||c>'9')return false;
        const unsigned d=c-'0';
        if(n>(limit-d)/10)return false;
        n=n*10+d;
    }
    if(!n)return false;
    out=n;
    return true;
}

// Parse actual attributes rather than matching substrings in quoted styles
// or data attributes. Duplicate, zero, nonnumeric and oversized spans fail closed.
bool ReadSpans(std::string_view attrs, Spans& spans) {
    std::size_t i=0;
    const auto ws=[](char c){return std::isspace(static_cast<unsigned char>(c))!=0;};
    while(i<attrs.size()) {
        while(i<attrs.size()&&ws(attrs[i]))++i;
        if(i==attrs.size())return true;
        if(attrs[i]=='/'){++i;while(i<attrs.size()&&ws(attrs[i]))++i;return i==attrs.size();}
        auto start=i;
        while(i<attrs.size()&&!ws(attrs[i])&&attrs[i]!='='&&attrs[i]!='/')++i;
        if(i==start)return false;
        auto key=Lower(std::string(attrs.substr(start,i-start)));
        while(i<attrs.size()&&ws(attrs[i]))++i;
        std::string_view value;
        if(i<attrs.size()&&attrs[i]=='=') {
            ++i;while(i<attrs.size()&&ws(attrs[i]))++i;if(i==attrs.size())return false;
            if(attrs[i]=='\''||attrs[i]=='"') {char q=attrs[i++];auto e=attrs.find(q,i);if(e==std::string_view::npos)return false;value=attrs.substr(i,e-i);i=e+1;}
            else {start=i;while(i<attrs.size()&&!ws(attrs[i]))++i;value=attrs.substr(start,i-start);}
        }
        if(key=="rowspan") {
            if(spans.hasRows||!PositiveSpan(value,1048576,spans.rows))return false;
            spans.hasRows=true;
        } else if(key=="colspan") {
            if(spans.hasCols||!PositiveSpan(value,16384,spans.cols))return false;
            spans.hasCols=true;
        } else if(key=="span") {
            if(spans.hasSpan||!PositiveSpan(value,16384,spans.span))return false;
            spans.hasSpan=true;
        }
    }
    return true;
}

// Excel exports a merge as one actual TD with rowspan/colspan, optionally
// accompanied by empty TRs and width-alignment rows. Any *second* TD (even
// blank) makes this a multi-cell copy and must preserve its native formats.
bool SingleExcelCellRange(const std::string& input, Spans& range) {
    HeaderField h0,h1,f0,f1;
    const auto head=std::min<std::size_t>(input.size(),16384);
    if(!Field(input,"StartHTML:",head,h0)||!Field(input,"EndHTML:",head,h1)||
       !Field(input,"StartFragment:",head,f0)||!Field(input,"EndFragment:",head,f1))return false;
    if(!(h0.value<=f0.value&&f0.value<=f1.value&&f1.value<=h1.value&&h1.value<=input.size()))return false;
    for(auto* f:{&h0,&h1,&f0,&f1})if(f->at+f->width>h0.value)return false;
    const std::string_view doc(input.data()+h0.value,h1.value-h0.value);
    const std::string lower=Lower(std::string(doc));
    unsigned tables=0,rows=0,cells=0,columns=0,groupColumns=0;
    bool table=false,row=false,cell=false,group=false;
    Spans groupSpan;
    for(std::size_t i=0;i<doc.size();) {
        i=doc.find('<',i);if(i==std::string_view::npos)break;
        if(doc.substr(i,4)=="<!--") {auto e=doc.find("-->",i+4);if(e==std::string_view::npos)return false;i=e+3;continue;}
        // Excel's generated width-alignment row is not a copied cell range.
        constexpr std::string_view align="<![if supportmisalignedcolumns]>";
        if(std::string_view(lower).substr(i,align.size())==align) {
            auto e=lower.find("<![endif]>",i+align.size());if(e==std::string::npos)return false;i=e+10;continue;
        }
        std::size_t j=i+1;char quote=0;
        for(;j<doc.size();++j){char c=doc[j];if(quote){if(c==quote)quote=0;}else if(c=='\''||c=='"')quote=c;else if(c=='>')break;}
        if(j==doc.size())return false;
        std::size_t t=i+1;bool closing=t<j&&doc[t]=='/';if(closing)++t;
        std::size_t e=t;while(e<j&&(std::isalnum(static_cast<unsigned char>(doc[e]))||doc[e]=='-'||doc[e]==':'))++e;
        auto name=std::string_view(lower).substr(t,e-t);
        if(!closing&&(name=="style"||name=="script")) {auto z=lower.find(std::string("</")+std::string(name),j+1);if(z==std::string::npos)return false;i=z;continue;}
        if(name=="table") {
            if(closing){if(!table||row||cell||group)return false;table=false;}
            else {if(table||++tables!=1)return false;table=true;}
        } else if(name=="tr") {
            if(closing){if(!row||cell)return false;row=false;}
            else {if(!table||row||group||++rows>1048576)return false;row=true;}
        } else if(name=="td"||name=="th") {
            if(closing){if(!cell)return false;cell=false;}
            else {
                if(!table||!row||cell||rows!=1||++cells!=1||
                   !ReadSpans(doc.substr(e,j-e),range)||range.span!=1)return false;
                cell=true;
            }
        } else if(name=="colgroup") {
            if(closing) {
                if(!group)return false;
                if(groupColumns&&groupSpan.hasSpan)return false;
                const unsigned add=groupColumns?groupColumns:groupSpan.span;
                if(add>16384-columns)return false;
                columns+=add;group=false;
            } else {
                if(!table||row||group||rows)return false;
                groupSpan={};groupColumns=0;
                if(!ReadSpans(doc.substr(e,j-e),groupSpan)||groupSpan.rows!=1||groupSpan.cols!=1)return false;
                group=true;
            }
        } else if(name=="col"&&!closing) {
            Spans col;
            if(!table||row||rows||!ReadSpans(doc.substr(e,j-e),col)||col.rows!=1||col.cols!=1)return false;
            auto& count=group?groupColumns:columns;
            if(col.span>16384-count)return false;
            count+=col.span;
        }
        i=j+1;
    }
    return tables==1&&cells==1&&!table&&!row&&!cell&&!group&&
           rows<=range.rows&&columns<=range.cols;
}

// Return the extent of one field; embedded tabs, CR/LF and escaped quotes
// inside an Excel-quoted field are content, not cell separators.
bool FirstExcelField(const std::wstring& text, std::size_t& i) {
    i=0;
    if(!text.empty()&&text[0]==L'"') {
        ++i;bool closed=false;
        while(i<text.size()) {
            if(text[i++]!=L'"')continue;
            if(i<text.size()&&text[i]==L'"'){++i;continue;}
            closed=true;break;
        }
        return closed;
    }
    while(i<text.size()&&text[i]!=L'\t'&&text[i]!=L'\r'&&text[i]!=L'\n')++i;
    return true;
}

bool ConsumeRecordEnd(std::wstring_view text,std::size_t& i) {
    if(i==text.size())return false;
    if(text[i]==L'\r'){++i;if(i<text.size()&&text[i]==L'\n')++i;return true;}
    if(text[i]==L'\n'){++i;return true;}
    return false;
}
}

bool IsSingleExcelCellHtml(const std::string& input) {
    Spans range;
    return SingleExcelCellRange(input,range);
}

bool IsSingleExcelCellText(const std::wstring& text) {
    std::size_t i=0;
    if(!FirstExcelField(text,i))return false;
    return i==text.size()||(ConsumeRecordEnd(text,i)&&i==text.size());
}

bool ExtractSingleExcelCellText(const std::string& html,const std::wstring& text,
                                std::wstring& cellText) {
    Spans range;
    if(!SingleExcelCellRange(html,range))return false;
    // Preserve the established ordinary cell behavior, including quoted text.
    if(IsSingleExcelCellText(text)) {cellText=text;return true;}
    if(range.rows==1&&range.cols==1)return false;
    std::size_t i=0;
    if(!FirstExcelField(text,i))return false;
    const auto fieldEnd=i;
    unsigned rows=0,cols=0;
    std::wstring_view terminator;
    // A merged range can be represented as a single field or as its rectangular
    // footprint. Only empty covered cells are permitted; each axis may be
    // collapsed to one, otherwise it must exactly match the HTML span.
    for(;;) {
        unsigned fields=1;
        while(i<text.size()&&text[i]==L'\t') {
            ++i;
            if(++fields>range.cols)return false;
        }
        if(++rows>range.rows|| (fields!=1&&fields!=range.cols)||
           (rows>1&&fields!=cols))return false;
        cols=fields;
        if(i==text.size())break;
        const auto e=i;
        if(!ConsumeRecordEnd(text,i))return false;
        if(rows==1)terminator=std::wstring_view(text).substr(e,i-e);
        if(i==text.size())break;
        // Subsequent fields must be empty covered placeholders.
        if(text[i]!=L'\t'&&text[i]!=L'\r'&&text[i]!=L'\n')return false;
    }
    if(rows!=1&&rows!=range.rows)return false;
    cellText=text.substr(0,fieldEnd);
    cellText.append(terminator);
    return true;
}

namespace {
int Hex(char c){if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;if(c>='A'&&c<='F')return c-'A'+10;return -1;}
unsigned Cp1252(unsigned c){static constexpr unsigned hi[]={0x20AC,0,0x201A,0x0192,0x201E,0x2026,0x2020,0x2021,0x02C6,0x2030,0x0160,0x2039,0x0152,0,0x017D,0,0,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,0x02DC,0x2122,0x0161,0x203A,0x0153,0,0x017E,0x0178};return c>=128&&c<160?hi[c-128]:c;}
struct RtfState{bool skip=false;unsigned uc=1;bool first=true;};

bool SkipFallback(std::string_view s,std::size_t& i,unsigned n){
    while(n){if(i>=s.size()||s[i]=='{'||s[i]=='}')return false;if(s[i]=='\r'||s[i]=='\n'){++i;continue;}
        if(s[i]=='\\'){if(i+1>=s.size())return false;if(s[i+1]=='\''){if(i+3>=s.size()||Hex(s[i+2])<0||Hex(s[i+3])<0)return false;i+=4;}
            else if(InList(s.substr(i+1,1),{"\\","{","}","~","-","_"}))i+=2;else return false;}
        else ++i;
        --n;
    }return true;
}

bool RtfRuns(std::string_view s,const TransformOptions& opts,const Replacements& replacements,std::vector<TextRun>& runs){
    if(s.substr(0,5)!="{\\rtf")return false;
    std::vector<RtfState> stack;std::size_t first=0;
    auto flush=[&]{TransformRuns(runs,first,opts,replacements);first=runs.size();};
    auto add=[&](std::size_t b,std::size_t e,unsigned cp){TextRun r{b,e,{}, {}};if(cp==0||cp>0xFFFF)return false;r.before.push_back(static_cast<wchar_t>(cp));runs.push_back(std::move(r));return true;};
    std::size_t i=0;
    while(i<s.size()){
        char c=s[i];
        if(c=='{'){if(stack.size()>=256)return false;auto v=stack.empty()?RtfState{}:stack.back();v.first=true;stack.push_back(v);++i;continue;}
        if(c=='}'){if(stack.empty())return false;bool skipped=stack.back().skip;stack.pop_back();++i;if(skipped)flush();if(stack.empty()){for(;i<s.size();++i)if(s[i]!='\r'&&s[i]!='\n'&&s[i]!='\0')return false;flush();return true;}continue;}
        if(stack.empty())return false;
        auto& state=stack.back();
        if(c=='\r'||c=='\n'){++i;continue;}
        if(c!='\\'){
            state.first=false;
            auto begin=i;while(i<s.size()&&s[i]!='\\'&&s[i]!='{'&&s[i]!='}'&&s[i]!='\r'&&s[i]!='\n')++i;
            if(!state.skip){TextRun r{begin,i,{}, {}};for(std::size_t k=begin;k<i;++k){unsigned cp=Cp1252(static_cast<unsigned char>(s[k]));if(!cp)return false;r.before.push_back(static_cast<wchar_t>(cp));}runs.push_back(std::move(r));}continue;
        }
        const auto begin=i++;if(i>=s.size())return false;
        c=s[i++];
        if(c=='*'){if(state.first){state.skip=true;flush();}else return false;continue;}
        if(c=='\''){if(i+2>s.size())return false;int a=Hex(s[i]),b=Hex(s[i+1]);if(a<0||b<0)return false;i+=2;state.first=false;if(!state.skip&&!add(begin,i,Cp1252((a<<4)|b)))return false;continue;}
        if(!std::isalpha(static_cast<unsigned char>(c))){state.first=false;if(!state.skip){unsigned cp=0;if(c=='\\'||c=='{'||c=='}')cp=static_cast<unsigned char>(c);else if(c=='~')cp=0xA0;else if(c=='_')cp=0x2011;else if(c=='-')cp=0xAD;else if(c=='\r'||c=='\n'){flush();continue;}else return false;if(!add(begin,i,cp))return false;}continue;}
        auto start=i-1;while(i<s.size()&&std::isalpha(static_cast<unsigned char>(s[i])))++i;
        auto word=s.substr(start,i-start);bool neg=false,hasNum=false;long n=0;if(i<s.size()&&s[i]=='-'){neg=true;++i;}while(i<s.size()&&std::isdigit(static_cast<unsigned char>(s[i]))){hasNum=true;if(n>100000000)return false;n=n*10+s[i++]-'0';}if(neg&&!hasNum)return false;if(neg)n=-n;if(i<s.size()&&s[i]==' ')++i;
        if(state.first&&InList(word,{"fonttbl","colortbl","stylesheet","info","generator","filetbl","listtable","listoverridetable","rsidtbl","themedata","colorschememapping","datastore","xmlnstbl","latentstyles","header","headerl","headerr","headerf","footer","footerl","footerr","footerf","footnote","annotation","pict","object","objdata","nonshppict","shppict","shp","shpinst","shprslt","listtext","pntext","fldinst","datafield","xmlopen","xmlclose","xmlattrname","xmlattrvalue","docvar","private","mmath"})){state.skip=true;flush();}
        if (state.first && !state.skip && !InList(word,{"rtf","ansi","ansicpg","uc","u","b","i","ul","ulnone","strike","super","sub","nosupersub","f","fs","cf","cb","highlight","lang","langfe","pard","plain","ql","qr","qc","qj","keep","keepn","intbl","trowd","clvertalt","field","fldrslt","rtlch","ltrch","loch","hich","langnp","insrsid","charrsid","ltrpar","rtlpar","par","line","tab","noproof","cgrid","cs","s","ltrmark","rtlmark","emdash","endash","lquote","rquote","ldblquote","rdblquote","bullet"})) return false;
        state.first=false;
        if(word=="bin"){if(!hasNum||n<0||static_cast<unsigned long>(n)>s.size()-i)return false;i+=static_cast<std::size_t>(n);if(!state.skip)return false;continue;}
        if(word=="uc"){if(!hasNum||n<0||n>16)return false;state.uc=static_cast<unsigned>(n);continue;}
        if(word=="u"){if(!hasNum||n<-32768||n>65535||!SkipFallback(s,i,state.uc))return false;if(!state.skip&&!add(begin,i,static_cast<unsigned>(n)&0xFFFF))return false;continue;}
        if(state.skip)continue;
        if(word=="ansicpg"&&(!hasNum||n!=1252))return false;
        if(InList(word,{"mac","pc","pca","v","deleted","revised","upr","ud","rtlch","ltrch","dbch","loch","hich","fcharset","cpg"})){
            // Unsupported encodings, revision/hidden text and alternate Unicode
            // representations are not safe to rewrite by this simple tokenizer.
            if(!InList(word,{"rtlch","ltrch","loch","hich"}))return false;
        }
        if(InList(word,{"par","line","tab","cell","row","nestcell","nestrow","sect","page","column"})){flush();continue;}
        unsigned cp=0;if(word=="emdash")cp=0x2014;else if(word=="endash")cp=0x2013;else if(word=="lquote")cp=0x2018;else if(word=="rquote")cp=0x2019;else if(word=="ldblquote")cp=0x201C;else if(word=="rdblquote")cp=0x201D;else if(word=="bullet")cp=0x2022;else if(word=="enspace")cp=0x2002;else if(word=="emspace")cp=0x2003;else if(word=="qmspace")cp=0x2005;
        if(cp&&!add(begin,i,cp))return false;
    }
    return false;
}

bool EncodeRtf(std::wstring_view s,std::string& out){
    out+="{";
    for(std::size_t i=0;i<s.size();++i){unsigned cp=static_cast<unsigned>(s[i]);if(!cp||cp>0x10FFFF)return false;if(cp=='\\'||cp=='{'||cp=='}'){out+='\\';out+=static_cast<char>(cp);}else if(cp=='\r'){if(i+1<s.size()&&s[i+1]=='\n')++i;out+="\\line ";}else if(cp=='\n')out+="\\line ";else if(cp=='\t')out+="\\tab ";else if(cp>=32&&cp<127)out+=static_cast<char>(cp);else{auto write=[&](unsigned x){out+="{\\uc1\\u";out+=std::to_string(x>=0x8000?static_cast<int>(x)-65536:static_cast<int>(x));out+="?}";};if(cp>0xFFFF){cp-=0x10000;write(0xD800+(cp>>10));write(0xDC00+(cp&0x3FF));}else write(cp);}}
    out+='}';return true;
}
} // namespace

bool RewriteRtfClipboard(const std::string& input,const TransformOptions& opts,const Replacements& replacements,std::string& output){
    std::vector<TextRun> runs;if(!RtfRuns(input,opts,replacements,runs))return false;
    output.clear();std::size_t pos=0;
    for(const auto& r:runs){output.append(input,pos,r.begin-pos);if(r.before==r.after)output.append(input,r.begin,r.end-r.begin);else if(!EncodeRtf(r.after,output))return false;pos=r.end;}
    output.append(input,pos,std::string::npos);return true;
}
} // namespace triplecopy
