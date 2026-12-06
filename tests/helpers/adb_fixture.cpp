#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <thread>
#include <vector>
int main(int argc,char** argv){
 std::vector<std::string> args(argv+1,argv+argc);std::map<std::string,std::string> config;
 if(const char* file=std::getenv("JLS_ADB_FIXTURE_FILE")){std::ifstream input(file);std::string line;while(std::getline(input,line)){auto at=line.find('=');if(at!=std::string::npos)config[line.substr(0,at)]=line.substr(at+1);}}
 if(const char* file=std::getenv("JLS_ADB_FIXTURE_LOG")){std::ofstream output(file,std::ios::app);for(const auto& a:args)output<<a<<'|';output<<'\n';}
 auto mode=config.count("state")?config["state"]:"connected";
 if(args.empty())return 1;
 if(args[0]=="version"){std::cout<<"Android Debug Bridge version 1.0.41\n";return 0;}
 if(args[0]=="devices"){std::cout<<"List of devices attached\nSERIAL123\t"<<(mode=="connected"?"device":mode)<<" model:Fixture product:Fixture device:Fixture\n";return 0;}
 if(args[0]=="connect"){if(mode=="timeout")std::this_thread::sleep_for(std::chrono::seconds(2));if(mode=="refused"){std::cerr<<"failed to connect: refused\n";return 1;}std::cout<<"connected to "<<args.back()<<'\n';return 0;}
 if(args[0]=="pair"){std::cout<<"Successfully paired\n";return 0;}
 if(args[0]=="disconnect"){std::cout<<"disconnected\n";return 0;}
 if(args.size()<3||args[0]!="-s")return 1;
 if(args[2]=="get-state"){if(mode=="timeout")std::this_thread::sleep_for(std::chrono::seconds(2));if(mode=="connected"){std::cout<<"device\n";return 0;}std::cerr<<"error: device "<<mode<<'\n';return 1;}
 if(args[2]!="shell"||args.size()<4)return 1;
 if(args[3]=="getprop"){const auto& property=args.back();if(property=="ro.product.manufacturer")std::cout<<"FixtureBrand";else if(property=="ro.product.model")std::cout<<"FixtureModel";else if(property=="ro.build.version.release")std::cout<<"14";else if(property=="ro.product.cpu.abi")std::cout<<"arm64-v8a";else if(property=="dhcp.wlan0.ipaddress")std::cout<<"192.0.2.20";std::cout<<'\n';return 0;}
 if(args[3]=="dumpsys"){std::cout<<"Current Battery Service state:\n  level: 50\n  scale: 100\n  status: 2\n  temperature: "<<(config.count("temperature")?config["temperature"]:"-50")<<'\n';return 0;}
 if(args[3]=="df"){std::cout<<"Filesystem 1K-blocks Used Available Use% Mounted on\n/dev/data 1000 400 600 40% /data\n";return 0;}
 if(args[3]=="cat"){std::cout<<"MemTotal: 1000 kB\nMemAvailable: "<<(config.count("available")?config["available"]:"600")<<" kB\n";return 0;}
 std::cerr<<"Unsupported fixture command\n";return 1;
}
