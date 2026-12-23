#include "FX.h"


FX::FX(int priority)
{
    this->priority = priority;
    _on = false;
}

FX::~FX()
{

}

uint FX::uids()
{
    return static_cast<unsigned int>(this->type);
}


