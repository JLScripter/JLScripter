#pragma once

#include "scanner.hpp"

class Comments
{
private:

    Scanner& scanner;

public:

    Comments(Scanner& scanner);

    bool ignorar();

};