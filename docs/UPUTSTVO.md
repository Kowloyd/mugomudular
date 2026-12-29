# Moog Modular – korisničko uputstvo

Virtuelni modularni sintisajzer. Radi kao VST3 u DAW-u ili kao samostalan program, a na macOS-u i kao AU.
Nazivi na panelu su na engleskom, pa su tako navedeni i ovdje. ([English version](MANUAL.md))

## 1. Prvi zvuk

1. Ubaci plugin na instrumentalnu traku, ili otvori samostalni program i izaberi zvučnu karticu u njegovim opcijama.
2. Otvori stranicu **PRESETS** i klikni na neki zvuk.
3. Sviraj na MIDI klavijaturi ili klikom na tastaturu na dnu prozora.

Strelice pored imena preseta u zaglavlju prelaze na prethodni i sljedeći zvuk.

## 2. Stranice

| Stranica | Čemu služi |
|---|---|
| PANEL | Svi osnovni moduli, redom kojim signal prolazi |
| CABINET | Nacrtan kabinet: kablovi, dodavanje i raspored modula |
| PRESETS | Izbor, čuvanje i poređenje zvukova, makroi, generator |
| MODULATION | Četiri LFO-a i matrica sa 16 veza |
| SEQUENCER | Sekvencer sa 64 koraka, arpeggiator, tempo i MIDI izlaz |
| EFFECTS | Devet efekata, bilo kojim redom |
| SCOPE | Osciloskop, spektar, stereo slika i mjerači |

## 3. Kako nastaje zvuk

VCO 1–4 i šum → **MIXER** → **904 FILTER** → **MULTIMODE** → **914 FIXED FILTER BANK** → **AMPLIFIER** → efekti → izlaz.

* **VCO**: *Range* je oktava (32' je najniže), *Fine* fino štimovanje, *Width* širina impulsa. VCO 3 obično modulira
  VCO 1 i 2 (*Exp FM*, *Lin FM*, *PWM Osc*). *Sync* zaključava oscilator na drugi.
* **904 FILTER**: glavni filter. *Cutoff* je svjetlina, *Resonance* naglašava granicu, a pri vrhu filter sam svira.
  *Env 2* određuje koliko ga otvara druga envelopa.
* **Envelope**: 1 upravlja glasnoćom, 2 filterom 904, 3 oscilatorima, 4 filterom Multimode.
* **CHARACTER**: *Analog* dodaje sitnu nestabilnost pravog hardvera.

Ako zvuk previše „gori", smanji *Drive* na filteru, *Saturation* u mikseru ili nivoe oscilatora.

## 4. Mono, poly i izražajnost

*Mode* bira **Mono** (jedan glas, sa *Unison* do osam slojeva) ili **Poly** (do 16 glasova). *Glide* klizi između nota.
Točkić, pritisak na dirku i *Timbre* (CC 74) mogu otvarati filter ili dodavati vibrato: podešava se u panelu **EXPRESSION**.
Za MPE klavijaturu uključi *MPE*. *MPE Range* mora biti isti kao na klavijaturi.

## 5. Kabinet i kablovi

* **Novi kabl**: povuci od jednog džeka do drugog. Kabl pocrveni i napiše razlog ako veza nije moguća.
* **Premještanje**: uhvati kraj kabla i spusti ga drugdje. Ako ga pustiš u prazno, kabl se briše.
* **Drugi kabl u zauzet ulaz**: drži *Shift*. Signali se sabiraju.
* **Novi modul**: otvori ladicu s modulima, pa klikni na modul ili ga prevuci na mjesto.
* **Raspored**: prevuci modul za naslov. Dvostruki klik na naslov ga skuplja na same džekove.
* **Uvećanje**: Ctrl (Cmd) i točkić miša. Pogled se pomjera prevlačenjem pozadine.
* **Poništavanje**: Ctrl+Z, a vraćanje Ctrl+Shift+Z ili Ctrl+Y (na macOS-u Cmd). *Delete* briše izabrani dodati modul.

Dugme **LIST** prikazuje iste veze kao spisak. Tu se podešava jačina svakog kabla, a negativna vrijednost obrće signal.
Modul označen kao zajednički (*shared*) postoji jednom za sve glasove.

**Moderni moduli**

* **Wavefolder** presavija vrhove talasa: što više *Fold*, to više alikvota. *Symmetry* dodaje parne.
* **Digital Oscillator** ima četiri tabele talasa: Harmonics, Vowels, Glass i Resonance. *Position* klizi kroz tabelu.
* **Quantizer** pomjera napon na najbližu notu izabrane skale.
* **Random Generator**: *Chance* je vjerovatnoća promjene, *Loop* ponavlja zadnjih 1–16 vrijednosti, a *Renewal* ih polako mijenja.

Primjer slučajne melodije u skali: Random *Stepped* → Quantizer *In*, Quantizer *Out* → VCO *Tune*.

## 6. Preseti

* Zvijezda označava omiljene. Pretraga gleda ime, oznake i opis.
* **SAVE AS** čuva novi zvuk. Fabrički se ne mogu mijenjati, pa sačuvaj kopiju.
* **A / B**: dva zvuka za poređenje. Klizač između njih pretapa jedan u drugi, a COPY kopira zvuk na drugu stranu.
* **MACROS**: osam dugmadi čiju ulogu određuje svaki preset. Najbolje mjesto za automatizaciju u DAW-u.
* **EXPORT / IMPORT**: razmjena preseta u fajlovima `.mmpreset`.

**Generator zvukova.** Izaberi vrstu (Bass, Lead, Pad, Drone, Sequence, Experimental), podesi *Complexity* i pritisni **GENERATE**.
Plugin smisli zvuk, sam ga odsluša i podesi mu glasnoću. Novi zvuk zamjenjuje prethodni, pa sačuvaj onaj koji ti se dopada.

Učitavanje preseta se ne može poništiti i ne upozorava na nesačuvane izmjene.

## 7. Modulacija

Svaki red matrice ima izvor, odredište i jačinu. Primjer: `LFO 1` → `Cutoff`, 20 %. *Scale* smanjuje raspon (npr. za
vibrato), a *Polarity* bira da li modulacija ide na obje strane ili na jednu.
LFO može imati svoju brzinu ili dužinu note u tempu pjesme. *Free* ide stalno, *Key* kreće s dirkom, a *One Shot* prođe jednom.

## 8. Sekvencer i arpeggiator

* **Run** svira kad pjesma krene, a **Key** dok držiš dirku. Dirka transponuje niz.
* Svaki korak ima visinu, trajanje, jačinu, vjerovatnoću, ratchet (ponavljanja), klizanje i trake A, B i Cutoff.
* Osam paterna se može nizati u lanac. Patern se može nasumično popuniti, kopirati, rotirati i sačuvati.
* **Arpeggiator** razlaže akord koji držiš. *Hold* ga zadržava kad pustiš dirke.
* *Source* bira tempo: iz DAW-a, sopstveni ili MIDI clock. *MIDI Out* šalje odsvirane note dalje.

## 9. Efekti i izlaz

Klik na pločicu uključuje efekat, a prevlačenje mijenja redosljed. *Limiter* drži izlaz ispod −1 dBFS i uključen je
fabrički. Ako stalno radi, smanji *Volume*.

## 10. Procesor

Najviše troši broj glasova. Zatim slijede *Oversampling* (2x je dovoljno za većinu zvukova, 4x i 8x služe za jak drive), fiksna
banka filtera i dodati moduli. Ako zvuk krcka, povećaj buffer zvučne kartice, smanji *Polyphony* ili vrati *Oversampling* na 2x.

## 11. Kad nešto ne radi

| Problem | Provjeri |
|---|---|
| Nema zvuka | *Volume*, nivoe u mikseru i da li je kabl do izlaza na mjestu (dugme za vraćanje klasičnih veza na stranici CABINET) |
| Zvuk ne prestaje | *Hold* na arpeggiatoru, sekvencer u režimu Run ili dugačak *Release* |
| Svira pogrešnu visinu | *Tune*, *Range*, *Semitone* i kabl do ulaza *Tune* |
| DAW ne vidi plugin | Da li je `.vst3` u pravom folderu i da li je urađeno novo skeniranje |

## 12. Gdje su fajlovi

| Sistem | Korisnički preseti |
|---|---|
| Windows | `%APPDATA%\Independent\Moog Modular\Presets` |
| macOS | `~/Library/Application Support/Independent/Moog Modular/Presets` |
| Linux | `~/.config/Independent/Moog Modular/Presets` |

Zvuk, veze, paterni i raspored kabineta čuvaju se i u DAW projektu.
