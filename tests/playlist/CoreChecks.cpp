#include "IdentityCases.hpp"
#include "SuggestCases.hpp"
#include <iostream>
int main(){try{playlistCoreCases();playlistIdentityCases();playlistSuggestCases();std::cout<<"PLAYLIST_CORE_PASS shared C++ parser/ranking/bounds/identity/suggestions\n";return 0;}catch(const std::exception &e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
