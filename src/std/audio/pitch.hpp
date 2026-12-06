#pragma once
#include <stdexcept>
#include <string>

inline int midiPitch(const std::string &name) {
    static constexpr int tones[]{9,11,0,2,4,5,7};
    if (name.size()<2 || name.size()>4 || name[0]<'A' || name[0]>'G')
        throw std::runtime_error("MusicNoteError: nota invalida: "+name);
    int tone=tones[name[0]-'A'];
    size_t i=1;
    if (name[i]=='#' || name[i]=='b') tone+=name[i++]=='#' ? 1 : -1;
    int octave=-1;
    if (name.substr(i)!="-1") {
        if (i+1!=name.size() || name[i]<'0' || name[i]>'9') throw std::runtime_error("MusicNoteError: oitava invalida: "+name);
        octave=name[i]-'0';
    }
    const int midi=12*(octave+1)+tone;
    if (midi<0 || midi>127) throw std::runtime_error("MusicNoteError: nota fora do intervalo MIDI.");
    return midi;
}
