#include "noise.h"
#include <cstdio>
#include <fstream>
#include <string>
using namespace blocki;
int main(int, char** argv){ std::ifstream in(argv[1]); std::vector<double> ref; std::string l; while (std::getline(in, l)) ref.push_back(std::stod(l));
  std::vector<double> out;
  for(int i=0;i<200;i++){ double x=(i*7.31-300.2), y=(i*3.17+11.9); int s=(int)(i*13); out.push_back(h2(i*37-500,i*11,s)); out.push_back(vn(x,y,s)); out.push_back(fbm(x*.013,y*.02,s)); out.push_back(hashf(x,y,i)); out.push_back(h3(i,-i*3,i*5,s)); out.push_back(vn3(x*.1,y*.1,x*.05,s)); out.push_back(nz(x,y,.0019,s)); }
  Mulberry r(4242); for(int i=0;i<50;i++) out.push_back(r());
  int bad=0; double worst=0; for(size_t i=0;i<out.size();i++){ double d=std::abs(out[i]-ref[i]); worst=std::max(worst,d); if(d>1e-12){ if(bad<5) printf("diff %zu: %.17g vs %.17g\n", i, out[i], ref[i]); bad++; } }
  printf("%zu values, %d differ, worst %.3g\n", out.size(), bad, worst); return bad?1:0; }
