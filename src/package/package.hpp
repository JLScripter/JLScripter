#ifndef PACKAGE_HPP
#define PACKAGE_HPP

#include <iostream>
#include <string>
#include <vector>


class PackageManager
{

private:

    std::vector<std::string> bibliotecas;


public:

    PackageManager();


    void install(
        const std::string& nome
    );


    void remove(
        const std::string& nome
    );


    void search(
        const std::string& nome
    );


    void list();

};


#endif