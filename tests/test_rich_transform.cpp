#include "../src/rich_transform.h"
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>
using namespace triplecopy;

static std::string field(const std::string& s,const std::string& name){auto i=s.find(name+":");assert(i!=std::string::npos);return s.substr(i+name.size()+1,10);}
static std::size_t off(const std::string& s,const std::string& name){return static_cast<std::size_t>(std::stoull(field(s,name)));}
static void set(std::string& s,const std::string& name,std::size_t v){auto i=s.find(name+":");assert(i!=std::string::npos);auto d=std::to_string(v);s.replace(i+name.size()+1,10,std::string(10-d.size(),'0')+d);}
static std::string html(std::string frag){std::string h="Version:1.0\r\nStartHTML:0000000000\r\nEndHTML:0000000000\r\nStartFragment:0000000000\r\nEndFragment:0000000000\r\nStartSelection:0000000000\r\nEndSelection:0000000000\r\nSourceURL:https://example.test/ol%C3%A1\r\n";std::string pre="<html><body><!--StartFragment-->",post="<!--EndFragment--></body></html>";auto b=h.size()+pre.size(),e=b+frag.size();set(h,"StartHTML",h.size());set(h,"EndHTML",e+post.size());set(h,"StartFragment",b);set(h,"EndFragment",e);set(h,"StartSelection",b);set(h,"EndSelection",e);return h+pre+frag+post;}
static std::string fragment(const std::string& s){auto b=off(s,"StartFragment"),e=off(s,"EndFragment");assert(off(s,"EndHTML")==s.size());assert(off(s,"EndSelection")==e);assert(s.substr(e,18)=="<!--EndFragment-->");return s.substr(b,e-b);}
int main(){
 TransformOptions opts;opts.trimSpaces=true;std::string out;
 auto a=html("<table style=\"color:red\"><tr><td><b>  Ol&aacute; </b><i>  voc&#234; </i></td><td><a href=\"https://example.test/olá\">Ａ！</a></td></tr></table>");
 assert(RewriteHtmlClipboard(a,opts,{},out));
 assert(fragment(out)=="<table style=\"color:red\"><tr><td><b>Ola </b><i>voce</i></td><td><a href=\"https://example.test/olá\">A!</a></td></tr></table>");
 assert(out.find("SourceURL:https://example.test/ol%C3%A1")!=std::string::npos);
 assert(RewriteHtmlClipboard(html("<b>Ａ</b><i>ß</i>😀"),opts,{},out));assert(fragment(out)=="<b>A</b><i>ss</i>😀");
 assert(RewriteHtmlClipboard(html("<span title='Ａ'>《abc》</span>"),opts,{},out));assert(fragment(out)=="<span title='Ａ'>&lt;abc&gt;</span>");
 assert(!RewriteHtmlClipboard(html("<script>alert('á')</script>"),opts,{},out));
 assert(!RewriteHtmlClipboard(html("<b>&invented;</b>"),opts,{},out));
 auto invalid=a;set(invalid,"EndFragment",999999);assert(!RewriteHtmlClipboard(invalid,opts,{},out));
 auto selected=a;set(selected,"StartSelection",off(selected,"StartFragment")+2);assert(!RewriteHtmlClipboard(selected,opts,{},out));
 auto unchanged=html("<span style='color:red'>ABC</span>");assert(RewriteHtmlClipboard(unchanged,opts,{},out)&&out==unchanged);
 // RTF markup and unrelated font metadata must stay byte-for-byte intact.
 std::string r="{\\rtf1\\ansi\\ansicpg1252{\\fonttbl{\\f0 Arial;}}{\\colortbl;\\red255\\green0\\blue0;}\\f0\\b  Ol\\'e1 \\b0 \\i  voc\\u234? \\i0\\par \\cf1 \\u65313?\\u65281?}";
 assert(RewriteRtfClipboard(r,opts,{},out));
 assert(out.find("{\\fonttbl{\\f0 Arial;}}{\\colortbl;\\red255\\green0\\blue0;}")!=std::string::npos);
 assert(out.find("\\b ")!=std::string::npos&&out.find("\\i ")!=std::string::npos&&out.find("\\cf1 ")!=std::string::npos);
 assert(out.find("{a}")!=std::string::npos&&out.find("{e}")!=std::string::npos&&out.find("{A}{!}")!=std::string::npos);
 assert(RewriteRtfClipboard("{\\rtf1\\ansi{\\*\\foo private-á}\\b  abc}",opts,{},out));assert(out.find("{\\*\\foo private-á}")!=std::string::npos);
 assert(!RewriteRtfClipboard("{\\rtf1\\ansi\\ansicpg932 \\'82\\'a0}",opts,{},out));
 assert(!RewriteRtfClipboard("{\\rtf1\\ansi\\u233?",opts,{},out));
 assert(!RewriteRtfClipboard("{\\rtf1\\ansi\\upr{abc}{\\*\\ud xyz}}",opts,{},out));
 assert(!RewriteRtfClipboard("{\\rtf1\\ansi{\\unrecognized private}}",opts,{},out));
 std::vector<std::size_t> map;auto plain=TransformTextMapped(L"  ß á  \n Ａ！",opts,{},&map);assert(plain==TransformText(L"  ß á  \n Ａ！",opts));assert(plain.size()==map.size()&&plain==L"ss a\nA!");assert(map[0]==2&&map[1]==2);
 // Excel single-cell range: verify both structural HTML and TSV independently.
 assert(IsSingleExcelCellHtml(html("<table><col width=64><tr><td>á</td></tr></table>")));
 assert(IsSingleExcelCellHtml(html("<TABLE><TR><TD style='color:red' rowspan='1' colspan=1>á</TD></TR></TABLE>")));
 assert(IsSingleExcelCellHtml(html("<table><col><tr><td>abc</td></tr><![if supportMisalignedColumns]><tr height=0 style='display:none'><td></td></tr><![endif]></table>")));
 assert(IsSingleExcelCellHtml(html("<style>.x{color:red}</style><table><tr><td class=x>line<br>two</td></tr></table>")));
 assert(!IsSingleExcelCellHtml(html("<table><tr><td>a</td><td></td></tr></table>")));
 assert(!IsSingleExcelCellHtml(html("<table><tr><td>a</td></tr><tr><td></td></tr></table>")));
 assert(IsSingleExcelCellHtml(html("<table><tr><td colspan='2'>merged</td></tr></table>")));
 assert(IsSingleExcelCellHtml(html("<table><tr><td rowspan=2>merged</td></tr></table>")));
 assert(IsSingleExcelCellHtml(html("<table><tr><td data-uri=http://example.test colspan=2>merged</td></tr></table>")));
 assert(!IsSingleExcelCellHtml(html("<table><col span=2><tr><td>a</td></tr></table>")));
 assert(!IsSingleExcelCellHtml(html("<table><tr><td><table><tr><td>nested</td></tr></table></td></tr></table>")));
 assert(!IsSingleExcelCellHtml(html("<table><tr><td>a</td></tr><tr style='display:none'><td></td></tr></table>")));
 assert(!IsSingleExcelCellHtml(html("<b>not a table</b>")));
 assert(IsSingleExcelCellText(L"olá"));
 assert(IsSingleExcelCellText(L"olá\r\n"));
 assert(IsSingleExcelCellText(L"\"one\ttwo\r\nthree\"\r\n"));
 assert(IsSingleExcelCellText(L"\"a\"\"b\"\r\n"));
 assert(!IsSingleExcelCellText(L"a\t"));
 assert(!IsSingleExcelCellText(L"a\tb\r\n"));
 assert(!IsSingleExcelCellText(L"a\r\n\r\n"));
 assert(!IsSingleExcelCellText(L"\"a\"\t\"b\"\r\n"));
 assert(!IsSingleExcelCellText(L"\"a"));
 // A merged cell counts as one logical cell, including its covered empty
 // TSV columns/rows. The resulting text matches the ordinary unmerged copy.
 std::wstring extracted;
 const auto normal=html("<table><tr><td>normal</td></tr></table>");
 const auto horizontal=html("<table><col span=3 width=64><tr><td colspan=3>merged</td></tr></table>");
 const auto vertical=html("<table><tr><td rowspan='3'>merged</td></tr><tr></tr><tr></tr></table>");
 const auto rectangle=html("<table><colgroup><col span=2></colgroup><tr><td colspan=2 rowspan=2>merged</td></tr><tr height=20></tr><![if supportMisalignedColumns]><tr height=0 style='display:none'><td></td><td></td></tr><![endif]></table>");
 const auto group=html("<table><colgroup span=2></colgroup><tr><td colspan='2'>merged</td></tr></table>");
 const auto partialMetadata=html("<table><col width=64><tr><td colspan=2 rowspan=3>merged</td></tr><tr></tr></table>");
 auto expect=[&](const std::string& h,const std::wstring& input,const std::wstring& wanted){
     assert(ExtractSingleExcelCellText(h,input,extracted)&&extracted==wanted);
 };
 expect(normal,L"olá\r\n",L"olá\r\n");
 expect(horizontal,L"  Ｏlá  \t\t\r\n",L"  Ｏlá  \r\n");
 assert(TransformText(extracted,opts)==L"Ola\r\n");
 expect(horizontal,L"merged\t\t",L"merged");
 expect(horizontal,L"merged\r\n",L"merged\r\n");
 expect(vertical,L"  abc  \r\n\r\n\r\n",L"  abc  \r\n");
 expect(vertical,L"merged\n\n\n",L"merged\n");
 expect(rectangle,L"merged\t\r\n\t\r\n",L"merged\r\n");
 expect(rectangle,L"merged\t\r\n",L"merged\r\n");
 expect(rectangle,L"merged\r\n\r\n",L"merged\r\n");
 expect(rectangle,L"\"one\ttwo\r\nthree\"\t\r\n\t\r\n",L"\"one\ttwo\r\nthree\"\r\n");
 expect(group,L"merged\t\r\n",L"merged\r\n");
 expect(partialMetadata,L"merged\t\r\n\t\r\n\t\r\n",L"merged\r\n");

 // Multiple independent cells, even if blank or merged themselves, stay rich.
 for(const auto& bad:{
     html("<table><tr><td colspan=2>merged</td><td></td></tr></table>"),
     html("<table><tr><td rowspan=2>merged</td></tr><tr><td></td></tr></table>"),
     html("<table><tr><td colspan=2>a</td><td colspan=2>b</td></tr></table>"),
     html("<table><tr><td colspan=2>a</td></tr><tr><td colspan=2>b</td></tr></table>"),
     html("<table><col span=3><tr><td colspan=2>a</td></tr></table>"),
     html("<table><colgroup span=2></colgroup><tr><td>a</td></tr></table>"),
     html("<table><tr><td colspan=0>a</td></tr></table>"),
     html("<table><tr><td rowspan=-1>a</td></tr></table>"),
     html("<table><tr><td colspan=2 colspan=3>a</td></tr></table>"),
     html("<table><tr><td colspan=9999999999999999999>a</td></tr></table>"),
     html("<table><tr></tr><tr><td rowspan=2>a</td></tr></table>"),
     html("<table><tr><td rowspan=2>a</td></tr><tr></tr><tr></tr></table>")
 }) assert(!ExtractSingleExcelCellText(bad,L"abc",extracted));
 assert(!ExtractSingleExcelCellText(normal,L"a\t",extracted));
 assert(!ExtractSingleExcelCellText(normal,L"a\r\n\r\n",extracted));
 assert(!ExtractSingleExcelCellText(horizontal,L"a\tb\t",extracted));
 assert(!ExtractSingleExcelCellText(horizontal,L"a\t",extracted));
 assert(!ExtractSingleExcelCellText(horizontal,L"a\t\t\t",extracted));
 assert(!ExtractSingleExcelCellText(horizontal,L"a\t\t\r\n\r\n",extracted));
 assert(!ExtractSingleExcelCellText(vertical,L"a\r\nb\r\n\r\n",extracted));
 assert(!ExtractSingleExcelCellText(vertical,L"a\r\n\r\n",extracted));
 assert(!ExtractSingleExcelCellText(rectangle,L"a\t\r\n\r\n",extracted));
 assert(!ExtractSingleExcelCellText(rectangle,L"a\t\r\n\tb\r\n",extracted));
 assert(!ExtractSingleExcelCellText(rectangle,L"a\t\r\n\"\"\t\r\n",extracted));
 std::puts("Mapped text, HTML, RTF and ordinary/merged Excel single-cell tests passed.");
}
