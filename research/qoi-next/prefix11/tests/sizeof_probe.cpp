#include "prefix11_codec.hpp"
#include <cstdio>
int main(){
    std::printf("type,bytes\n");
#define P(T) std::printf("%s,%zu\n", #T, sizeof(T))
    P(prefix11::Stats); P(prefix11::Workspace);
    P(prefix11::CopyHistAccess); P(prefix11::RowRunHistAccess); P(prefix11::StageAccess); P(prefix11::NormalAccess);
    P(prefix11::Qnc2Core); P(prefix11::ContainerCore); P(prefix11::DeferredRowEncoder);
    P(mem10::RowStage); P(mem10::BitWriter); P(mem10::StreamEncoderCore); P(mem10::RowEncoder);
    return 0;
}
