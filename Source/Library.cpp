#include "Library.h"
#include <BinaryData.h>
using namespace juce;

bool isNewer (const String& version, const String& than)
{
    const auto a = StringArray::fromTokens (version, ".", ""), b = StringArray::fromTokens (than, ".", "");
    for (int i = 0; i < 3; ++i) if (a[i].getIntValue() != b[i].getIntValue()) return a[i].getIntValue() > b[i].getIntValue();
    return false;
}

const Preset* Library::find (size_t artist, const String& name) const
{
    if (artist < sounds.size()) for (auto& p : sounds[artist]) if (p.name == name) return &p;
    return nullptr;
}

std::shared_ptr<const Library> Library::parse (const String& json)
{
    const var root = JSON::parse (json);
    if ((int) root["format"] != 1) return nullptr;
    auto lib = std::make_shared<Library>(); lib->revision = root["revision"];
    for (auto& a : artists())
    {
        std::vector<Preset> list;
        if (auto* all = root["artists"][Identifier (a.id)].getArray())
            for (auto& v : *all)
            {
                // "needs" marks a sound that uses controls an older version of the plugin does not have
                if (isNewer (v["needs"].toString(), TS_VERSION)) continue;
                Preset p { v["name"].toString(), v["note"].toString(), v["reference"].toString(), {} };
                if (p.name.isEmpty()) continue;
                if (auto* o = v["values"].getDynamicObject())
                    for (auto& d : a.params) if (o->hasProperty (d.id))
                        if (const float x = (float) (double) o->getProperty (d.id); std::isfinite (x)) p.values[d.id] = jlimit (d.lo, d.hi, x);
                list.push_back (std::move (p));
            }
        if (list.empty()) return nullptr;
        lib->sounds.push_back (std::move (list));
    }
    return lib;
}

std::shared_ptr<const Library> Library::newest (const File& downloaded)
{
    static const auto builtIn = parse (String::fromUTF8 (BinaryData::presets_json, BinaryData::presets_jsonSize));
    jassert (builtIn != nullptr);
    if (downloaded.existsAsFile() && downloaded.getSize() < 4'000'000)
        if (auto d = parse (downloaded.loadFileAsString()); d != nullptr && d->revision > builtIn->revision) return d;
    return builtIn;
}
