#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>

int main(int argc, char** argv)
{
    std::string mode, out, tmpl;
    for (int i=1;i<argc;++i) {
        std::string a=argv[i];
        if (a=="--mode" && i+1<argc) mode=argv[++i];
        else if (a=="--out" && i+1<argc) out=argv[++i];
        else if (a=="--output" && i+1<argc) out=argv[++i];
        else if (a=="--template" && i+1<argc) tmpl=argv[++i];
    }
    if (mode=="ok") {
        std::cout << "{\"type\":\"progress\",\"stage\":\"start\",\"message\":\"start\"}" << std::endl;
        std::cout << "{\"type\":\"progress\",\"stage\":\"processing\",\"frames_processed\":1,\"frames_total\":2,\"frames_detected\":1,\"frames_without_detection\":0,\"message\":\"p1\"}" << std::endl;
        std::cout << "{\"type\":\"result\",\"stage\":\"complete\",\"ok\":true,\"frames_processed\":2,\"frames_detected\":2,\"frames_without_detection\":0}" << std::endl;
        return 0;
    }
    if (mode=="copynpz") {
        if (!tmpl.empty() && !out.empty()) {
            std::error_code ec;
            std::filesystem::create_directories(std::filesystem::path(out).parent_path(), ec);
            std::filesystem::copy_file(tmpl, out, std::filesystem::copy_options::overwrite_existing, ec);
        }
        std::cout << "{\"type\":\"progress\",\"stage\":\"processing\",\"frames_processed\":2,\"frames_total\":2,\"frames_detected\":2,\"frames_without_detection\":0,\"message\":\"done\"}" << std::endl;
        std::cout << "{\"type\":\"result\",\"stage\":\"complete\",\"ok\":true,\"frames_processed\":2,\"frames_detected\":2,\"frames_without_detection\":0,\"output\":\"" << out << "\"}" << std::endl;
        return 0;
    }
    if (mode=="fail") {
        std::cout << "{\"type\":\"progress\",\"stage\":\"start\"}" << std::endl;
        std::cerr << "something went wrong" << std::endl;
        std::cout << "{\"type\":\"error\",\"stage\":\"error\",\"ok\":false,\"error\":\"boom\"}" << std::endl;
        return 2;
    }
    if (mode=="timeout") {
        std::cout << "{\"type\":\"progress\",\"stage\":\"start\"}" << std::endl;
        std::cout.flush();
        std::this_thread::sleep_for(std::chrono::seconds(30));
        return 0;
    }
    if (mode=="stderr") {
        std::cerr << "diagnostic line 1" << std::endl;
        std::cerr << "diagnostic line 2" << std::endl;
        std::cout << "{\"type\":\"result\",\"stage\":\"complete\",\"ok\":true,\"frames_processed\":0,\"frames_detected\":0,\"frames_without_detection\":0}" << std::endl;
        return 0;
    }
    if (mode=="spaces") {
        for (int i=1;i<argc;++i) std::cout << "ARG:" << argv[i] << std::endl;
        std::cout << "{\"type\":\"result\",\"stage\":\"complete\",\"ok\":true,\"frames_processed\":1,\"frames_detected\":1,\"frames_without_detection\":0}" << std::endl;
        return 0;
    }
    if (mode=="writefile") {
        if (!out.empty()) { std::ofstream f(out, std::ios::binary); f << "dummy"; }
        std::cout << "{\"type\":\"result\",\"stage\":\"complete\",\"ok\":true,\"frames_processed\":1,\"frames_detected\":1,\"frames_without_detection\":0,\"output\":\"" << out << "\"}" << std::endl;
        return 0;
    }
    std::cerr << "unknown mode" << std::endl;
    return 3;
}
