#include "artists/JackGarratt.h"
#include "artists/Polyphia.h"
#include "artists/Avralize.h"

const std::vector<Artist>& artists()
{
    static const std::vector<Artist> all { jackGarratt(), polyphia(), avralize() };   // append only
    return all;
}
