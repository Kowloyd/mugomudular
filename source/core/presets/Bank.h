#pragma once

#include "presets/Preset.h"

#include <span>
#include <string_view>

namespace mm
{

/** Factory sounds are written by hand in a shorthand, one line per part of the instrument:

    # Name | tags | description
    o1 saw 16 80 fine=3        oscillator: waveform, range, level (oscillators not listed are silent)
    n pink 20                  noise: colour, level
    f 400 30 3.2 33 drive=6    filter: cutoff, resonance, envelope amount, key tracking
    e1 3 400 80 150            envelope: attack, decay, sustain, release
    l1 sine 5.2 fade=400       LFO: wave, rate in Hz or a note length
    x voice.mode=poly          any parameter by its ID
    m lfo1 cutoff 20 quarter   next slot of the matrix: source, destination, amount, options
    k Growl filter.drive 40    next macro: name (_ for a space), then targets with amounts in % of their travel
    + osc vco waveform=saw     adds a module: ID, type, values
    ~ osc.out mixer.vco4 0.8   adds a cable
    ! filter.out multimode.in  removes one of the classic patch
    = osc                      marks a module as shared by all voices
    c osc fine 1               patch control 1 drives a value of an added module
    s A 0 12! . 7~ 3x2 5?50    pattern: semitones; ! accent, ~ glide, _ long, ' short, xN ratchet, ?N chance, . rest
    sa / sb / sc A 0 50 -100   its lanes A, B and cutoff, in %
    q key 1/16 seq.root=36     sequencer: mode, rate
    a up 2 1/16 arp.gate=60    arpeggiator: mode, octaves, rate
    fx delay tape 1/8_D 45 20  an effect, switched on: its main settings in the order below, then name=value
         sat type drive mix | dist type drive mix | crush bits rate mix | phaser rate depth mix | flanger rate depth mix
         chorus rate depth mix | delay type time feedback mix | reverb type decay mix | stereo width
    fo delay dist              order of the effects; those not named follow
    v -8                       master level, chosen so that all sounds are about equally loud */
struct BankEntry
{
    std::string_view name, tags, description, body;
};

[[nodiscard]] std::vector<BankEntry> splitBank (std::string_view bank);
[[nodiscard]] Preset readBankEntry (std::string_view category, const BankEntry&, std::vector<std::string>& problems);

struct FactoryBank
{
    std::string_view category, text;
};

[[nodiscard]] std::span<const FactoryBank> factoryBanks() noexcept;

} // namespace mm
