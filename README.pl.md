# Linux na Redmi Note 8T (willow)

<img src="zdjecia/btop.png" width="270" align="right" alt="btop na konsoli Redmi Note 8T, pod nim klawiatura na ekranie">

Zwykły Linux 7.4 z kernel.org i Ubuntu 24.04 uruchamiane wprost z pamięci telefonu Xiaomi Redmi Note 8T. Bez Androida, bez jego jądra, bez kontenera.

*English: [README.md](README.md)*

> **Uwaga.** Instalacja kasuje Androida i wszystkie dane, a pomyłka przy partycjach może trwale odebrać telefonowi sieć. Robisz to na własną odpowiedzialność. Gotowy obraz został wgrany od zera na jeden telefon.

## Gotowy obraz

W [Releases](https://github.com/benoirczar-ml/redmi-note8t-linux/releases) leży obraz do wgrania przez fastboot: Debian 13, to jądro i te narzędzia. Ma klawiaturę na ekranie i krótki kreator WiFi, strefy czasowej i limitu ładowania, więc po wgraniu komputer nie jest potrzebny. Najpierw przeczytaj [INSTALL.md](INSTALL.md) (po angielsku).

To Debian, a nie Ubuntu, bo przerobionego Ubuntu nie wolno rozdawać bez umowy z Canonical.

Klawisz `Aa` przełącza konsolę na mniejszą czcionkę, 90 znaków w linii, dla programów takich jak btop. Jest nowszy niż obraz v1.0.

## Co działa

Sprawdzone na dwóch telefonach, oba z panelem EBBG. Miały w środku różne aparaty.

| Element | Stan |
|---|---|
| Procesor, skalowanie taktowania, temperatury | działa |
| WiFi 5 GHz | działa, ok. 100 Mb/s, z PMF |
| Bluetooth, NFC (odczyt), podczerwień, latarka | działa |
| Sieć i konsola po USB | działa |
| Bateria, ładowanie, limit ładowania | działa; powyżej limitu telefon zasila kabel, a bateria stoi |
| GPU Adreno 610 | działa |
| Sprzętowe wideo (H.264, HEVC, VP9) | działa; używać GStreamera, nie `h264_v4l2m2m` z ffmpeg |
| Aparaty (5 sztuk) | robią zdjęcia z automatyczną ekspozycją i kolorami; główny na jednym z telefonów działa na 2 z 4 linii (15 kl./s); przedniego na drugim telefonie nie próbowaliśmy |
| Głośnik z ochroną, słuchawka, mikrofony | działa |
| Akcelerometr, żyroskop, kompas, światło | działa; kompas wymaga kalibracji |
| Czujnik zbliżeniowy | odczyt jest, ale na testowym telefonie stale pokazuje „blisko”, tak samo jak w Androidzie |
| GPS | działa (GPS i GLONASS) |
| LTE: rejestracja, USSD, odbiór SMS, dane | działa z ograniczeniami |
| Obraz na telewizorze (Miracast) | działa, 1080p30 |
| Dotyk | działa, także jako gładzik do pulpitu na telewizorze |
| Ekran i podświetlenie | działają; podświetlenie sprawdzone tylko z układem LM3697, pierwszy telefon ma je uszkodzone |
| Wibracja, gniazdo słuchawkowe, rozmowy | nie działa albo niesprawdzone |
| Czytnik linii papilarnych | nie działa, wymaga zamkniętego programu |

Panele: EBBG i Tianma (oba NT36672A). Trzeci wariant, Huaxing FT8719, nie jest obsługiwany.

## Ile to zajmuje i ile zużywa

Zmierzone na telefonie, średnia z minuty, zasilanie z baterii, WiFi włączone, radio komórkowe wyłączone.

| Stan | Procesor (całość) | Zajęta pamięć | Pobór mocy | Na baterii (80%, szacunek) |
|---|---|---|---|---|
| Serwer, ekran zgaszony | 0,2% | 308 MB | 0,29 W | ok. 42 h |
| Serwer, ekran włączony | 0,3% | 309 MB | 0,59 W | ok. 21 h |
| Pulpit 1080p na telewizorze, ekran telefonu zgaszony | 3,5% | 487 MB | 0,70 W | ok. 17 h |

- Telefon ma 3,5 GB pamięci dostępnej dla systemu i 48 GB na dane.
- Pomiar z włączonym ekranem jest **bez podświetlenia**, bo na mierzonym telefonie nie działa. Ze sprawnym będzie wyraźnie więcej.
- Czas na baterii policzony dla fabrycznej pojemności 4000 mAh. Zużyta bateria wytrzyma krócej.
- Najcieplejsze miejsce miało we wszystkich trzech stanach 37°C.
- **Dysk:** 3 GB razem z narzędziami, pulpitem i kompilatorem, z czego 0,9 GB to dziennik i pamięć podręczna `apt`, które można wyczyścić.
- **Start:** 27 sekund, z czego 3,5 s jądro. Resztę zajmuje głównie uruchamianie modemu, od którego zależy WiFi.

## Co zrobiliśmy i jak to działa

Oficjalny Linux zna już ten procesor (Snapdragon 665, SM6125) i podstawowy opis telefonu. Brakowało sterowników do większości układów na płycie albo miały błędy. Stąd 36 łatek, opis sprzętu (`opis/willow-serwer.dts`) i skrypty dla Ubuntu.

### Start systemu
Bootloader Xiaomi uruchamia nasze jądro z partycji `boot`, tak jak uruchamiałby Androida. Mały program startowy szuka partycji z Ubuntu, blokuje zapis na wszystkie pozostałe i przekazuje sterowanie do zwykłego systemd. Dalej to normalne Ubuntu: `apt`, SSH, usługi.

### WiFi i modem
Układ WiFi nie ma własnego procesora, jego program działa w modemie. Dlatego najpierw startuje modem, potem WiFi, a usługa `willow-straznik` podnosi oba po awarii.

W sterowniku `ath10k` poprawiliśmy cztery rzeczy. Najważniejsza: przy sieciach z ochroną ramek (PMF) sterownik nie mówił o niej układowi. Prośby o łączenie pakietów szły bez szyfrowania, router je odrzucał i nadawanie stawało na 0,3 s co 1,3 s.

| | Przed | Po |
|---|---|---|
| Opóźnienie do routera | ok. 10 ms, skoki do 160 ms | 1 ms |
| Wysyłanie | 22 Mb/s | 104 Mb/s |
| Odbiór | 30 Mb/s | 126 Mb/s |

Dane z karty SIM idą przez układ IPA, do którego dopisaliśmy obsługę tego procesora.

### Ekran i dotyk
- **Napięcia:** własny sterownik przetwornicy LCDB w układzie PMI632 podaje panelowi +5,5 V i −5,5 V.
- **Panel:** do istniejącego sterownika NT36672A doszły dwa panele tego telefonu, EBBG i Tianma.
- **Czarny ekran:** układ graficzny zaczynał pobierać następną klatkę za wcześnie i zatykał łącze już przy pierwszej. Wyłączenie tego zapasu dało stabilne 60 klatek/s.
- **Dotyk:** własny sterownik SPI. Kontroler nie ma pamięci stałej, więc dostaje program przy każdym włączeniu, a po zgaszeniu ekranu wstaje razem z panelem.
- **Podświetlenie:** sterownik KTD3136/KTD3137 i zamiennika LM3697.

Polecenie `ekran-stan` czyta rejestry łącza i pokazuje, czy obraz płynie, nawet gdy ekran jest ciemny.

### Dźwięk
Dźwięk przechodzi przez osobny procesor (ADSP), a głośnik napędza wzmacniacz MAX98937 z własnym sterownikiem. Głośnik chroni fabryczny algorytm w ADSP, który na bieżąco mierzy opór cewki i z niego liczy temperaturę. **Bez działającej ochrony sterownik odmawia grania.** Telefony bez fabrycznej kalibracji startują z wartością przeciętnego głośnika, a `dzwiek kalibruj` mierzy prawdziwą. W próbie na pełnej głośności cewka zatrzymała się na 82°C przy progu 95°C.

### Aparaty
Cztery matryce (S5KGM1, OV13855, S5K4H7, GC2375H) dostały własne sterowniki, a OV02A10 i OV8856 poprawione istniejące. Xiaomi składało ten sam model z różnych części:

| Aparat | Spotkane matryce |
|---|---|
| Główny | S5KGM1 |
| Szeroki | S5K4H7 albo OV8856 |
| Makro | OV02A10 albo GC2375H |
| Głębia | OV02A10 |
| Przedni | OV13855 |

Jedno jądro obsługuje oba zestawy. Matryca bez sterownika nie blokuje już pozostałych, a `dmesg` podaje ją jako `sensor ... is missing`. Oprogramowanie telefonu wymienia jeszcze IMX582, OV13B10, GC02M1 i Hi259; tych tu na razie nie ma.
 Poprawiliśmy też tor obrazu, bo na jednym wejściu wiszą po dwa aparaty. Surowy obraz przerabia skrypt `zdjecie`: sam dobiera ekspozycję, ostrość i kolory, uśrednia klatki i obraca zdjęcie według akcelerometru.

### Wideo i telewizor
Koder i dekoder Venus pracują sprzętowo. `tv-ekran` to własny nadajnik Miracast: zestawia WiFi Direct z telewizorem i wysyła pulpit albo film w 1080p. Pulpit jest przeliczany tylko wtedy, gdy coś się na nim zmienia, więc całość zajmuje ok. 3% procesora.

`gladzik` zamienia ekran telefonu w mysz: ruch, klik, przeciąganie, przewijanie dwoma palcami i prawy przycisk.

### Bateria
Własny sterownik ładowania PMI632 dobiera prąd do źródła (500 mA z portu USB, do 1500 mA z ładowarki) i do temperatury baterii. Po dojściu do limitu, np. 80%, telefon żyje z kabla, a przez baterię nie płynie prąd. Przy pustej baterii system sam się zamyka.

### Pozostałe
- **Luźny kabel USB** (nic na drugim końcu) przełączał port dwa razy na sekundę. Teraz po trzech próbach powinien robić przerwę; tego jeszcze nie sprawdziliśmy.
- **Czujniki** obsługuje ADSP, a wyniki czyta polecenie `czujniki`.
- **GPS** działa w modemie, bez internetu. Pierwsza pozycja zajęła 6,5 minuty przy oknie, kolejna sekundę.
- **Przycisk zasilania:** krótkie naciśnięcie gasi i włącza ekran, przytrzymanie 5 sekund wyłącza telefon.
- **USB** sam przełącza się między siecią do komputera a trybem hosta dla klawiatur i czytników.

## Zamknięte pliki

Tego repozytorium **nie wystarczy** pobrać. Oprogramowanie modemu, WiFi, procesora dźwięku, dotyku i GPU oraz ustawienia czterech matryc należą do Qualcomma i Xiaomi, więc ich tu nie ma. Skrypt `willow-firmware` kopiuje je z partycji Twojego telefonu, tylko do odczytu. Wyjątek to `qcom/a630_sqe.fw`, który weź z projektu [linux-firmware](https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git).

Dlatego partycje `modem`, `vendor`, `dsp`, `bluetooth` i `persist` muszą zostać nietknięte.

## Budowanie

```
./buduj.sh                      # jądro, moduły, obraz boot
./rootfs.sh ~/.ssh/klucz.pub    # Ubuntu z Twoim kluczem, dla siebie
./obraz.sh                      # obraz Debiana do wgrania, taki jak w Releases
```

Warianty opisu sprzętu, np. `OPCJE="-DBEZ_EKRANU" ./buduj.sh`:

| Opcja | Dla kogo |
|---|---|
| *(brak)* | sprawny telefon z panelem EBBG |
| `-DPANEL_TIANMA` | panel Tianma |
| `-DBEZ_PODSWIETLENIA` | układ podświetlenia nie odpowiada |
| `-DBEZ_EKRANU` | działa dotyk, a obrazu nie ma: ekran służy jako gładzik do pulpitu na telewizorze |

## Instalacja własnego Ubuntu w skrócie

1. Odblokuj bootloader (Mi Unlock) i wgraj TWRP na partycję `recovery`. Wejdź do niego od razu zasilaniem i podgłaśnianiem: MIUI przy każdym starcie przywraca własne recovery, a `fastboot boot` tu nie działa.
2. **Zrób pełną kopię wszystkich partycji** i trzymaj ją poza telefonem. Kopia `modemst1`, `modemst2`, `fsg` i `persist` zawiera IMEI i kalibrację tego egzemplarza: nie publikuj jej i nie wgrywaj na inny telefon.
3. Z TWRP sformatuj `userdata` jako ext4 z etykietą `willow-emmc` i rozpakuj na nią `rootfs.tar`.
4. Wpisz sieć w `/etc/wpa_supplicant/wpa_supplicant-wlan0.conf` (obok jest przykład).
5. Wyzeruj partycję `dtbo` (najpierw kopia!), bo bootloader dokłada z niej fabryczne nakładki, i wgraj `willow-boot.img` na `boot`.
6. Po starcie podłącz USB: `ssh root@192.168.7.2`. Uruchom `willow-firmware`, dograj `a630_sqe.fw` i zrestartuj.

Program startowy blokuje zapis na wszystkie partycje poza systemową. Modem dostaje dane przez `rmtfs` w trybie tylko do odczytu.

## Polecenia na telefonie

`ladowanie 80` (limit ładowania), `tv-ekran` (pulpit na telewizorze), `gladzik wlacz` (ekran jako gładzik), `dzwiek glosnik cicho|normalnie|pelna`, `zdjecie glowny plik.jpg`, `ekran-stan` (stan łącza ekranu), `gps-sprawdz`, `siec-sprawdz`, `czujniki`.

Czujniki potrzebują dodatkowo programu `hexagonrpcd` z projektu [hexagonrpc](https://github.com/linux-msm/hexagonrpc).

## Podziękowania

- **[Huabin1010, ginkgo-mainline-linux](https://github.com/Huabin1010/ginkgo-mainline-linux)** (GPL-2.0): Linux na bliźniaczym Redmi Note 8. Od jego obrazu zaczęły się nasze próby. Z jego pracy pochodzi podstawa konfiguracji jądra, przyczyna czarnego ekranu razem z rozwiązaniem oraz jedno ustawienie podświetlenia.
- **Barnabas Czeman** i **Gabriel Gonzales**: opis Redmi Note 8 i 8T w oficjalnym Linuksie, na którym stoi nasz.
- **Vladimir Zapolskiy (Linaro)**: sterownik matrycy S5KJN1, z którego powstały sterowniki trzech matryc.
- **Xiaomi**: źródła jądra `ginkgo-q-oss` (GPL), z których wiadomo, jak sterować dotykiem, ładowaniem, napięciami ekranu i podświetleniem.
- **linux-msm** i autorzy Linuksa: cała reszta.

## Jak to powstało

Projekt prowadzi [benoirczar-ml](https://github.com/benoirczar-ml): pomysł, sprzęt, decyzje i próby na prawdziwym telefonie. Większość kodu i dokumentacji napisał na jego zlecenie Claude, asystent AI firmy Anthropic.

## Licencja

GPL-2.0, tak samo łatki jądra, jak i skrypty.
