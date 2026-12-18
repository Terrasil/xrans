# XRANS

Eksperymentalny szyfr strumieniowy w C++23/26. Biblioteka działa na buforach użytkownika i nie alokuje pamięci dynamicznie w rdzeniu. Kompilator automatycznie wektoryzuje obliczenia dla niezależnych bloków. Rozmiar stanu, liczbę rund i stopień równoległości ustala się podczas kompilacji.

**Wyłącznie do badań na danych syntetycznych.** Warianty 4 i 5 rund ujawniają zależność między blokami tekstu jawnego. Dla 6 do 24 rund bezpieczeństwo pozostaje nieustalone. Domyślne 512/12 jest punktem odniesienia do testów. XRANS nie uwierzytelnia danych. Zmiana bitu szyfrogramu zmienia odpowiedni bit po odszyfrowaniu. Błędny klucz lub nonce nie powoduje błędu funkcji `decrypt`.

## Integracja

Dodaj katalog `include` do ścieżek nagłówków. `<xrans.hpp>` udostępnia rdzeń, a opcjonalny `<xrans/random.hpp>` generuje klucze i nonce z użyciem systemowego źródła losowości. Obie funkcje generatora zwracają pusty `std::optional`, jeśli źródło jest niedostępne lub zgłosi błąd.

```cpp
#include <xrans.hpp>
#include <xrans/random.hpp>
#include <array>

int main() {
    auto key = xrans::generate_key();
    auto nonce = xrans::generate_nonce();
    if (!key || !nonce) return 1;

    std::array<std::byte, 4096> input{}, output{};
    input[0] = std::byte{42};

    if (!xrans::encrypt(input, output, *key, *nonce)) return 2;
    if (!xrans::decrypt(output, *key, *nonce)) return 3;
    return output == input ? 0 : 4;
}
```

Zapisz przykład w `main.cpp` obok katalogu `include`. Poniższe polecenie dostraja kod do procesora kompilacji na x86-64 z GCC.

```sh
g++ -std=c++23 -O3 -march=native -mtune=native -mprefer-vector-width=512 -fvect-cost-model=unlimited -fsched-pressure -frename-registers -Iinclude main.cpp -o example
```

Na Windows z MinGW-w64 dodaj na końcu `-lbcrypt`, jeśli używasz systemowego generatora. Sam rdzeń nie wymaga dodatkowego linkowania. Stosuj zgodne opcje architektury we wszystkich jednostkach translacji. Przy dystrybucji na inne komputery dopasuj profil instrukcji do docelowych procesorów.

## API

Klucz i nonce mają po 32 bajty. Obiekty `xrans::key` i `xrans::nonce` można również skonstruować z `std::array<std::byte, 32>`. Zachowaj klucz w tajemnicy. Nonce można przechowywać obok szyfrogramu.

**Dla każdego nowego szyfrowania pod tym samym kluczem użyj unikatowego nonce.** Każde wywołanie zaczyna od bloku 0. Dotyczy to również kolejnych fragmentów jednego pliku. Biblioteka nie śledzi wykorzystanych nonce. Powtórzenie pary klucz i nonce powtarza strumień i ujawnia XOR wiadomości. Do odszyfrowania użyj tego samego klucza, nonce, rozmiaru stanu i liczby rund co przy szyfrowaniu.

| Operacja | W miejscu | Osobny bufor |
|---|---|---|
| Szyfrowanie | `xrans::encrypt(data, key, nonce)` | `xrans::encrypt(src, dst, key, nonce)` |
| Odszyfrowanie | `xrans::decrypt(data, key, nonce)` | `xrans::decrypt(src, dst, key, nonce)` |

Źródło ma typ `std::span<const std::byte>`, a bufor zapisywany `std::span<std::byte>`. Długość wyniku jest równa długości wejścia. Obsługiwane są też puste wiadomości i niepełne bloki. Nadmiarowe bajty celu pozostają bez zmian. Identyczny początek buforów oznacza pracę w miejscu. Funkcje zwracają `false` m.in. dla niedozwolonego nałożenia zakresów, zbyt małego bufora lub przekroczenia limitu długości. `true` potwierdza jedynie wykonanie operacji.

Przy wielu wiadomościach można przygotować klucz raz. Dla obiektu `xrans::key k` utwórz `xrans::prepared_key ctx{k}`. Następnie wywołuj `ctx.encrypt(data, nonce)` i `ctx.decrypt(data, nonce)`. Wersje z osobnymi buforami przyjmują `(src, dst, nonce)`.

## Konfiguracja

```cpp
#include <xrans.hpp>

using X = xrans::config<xrans::parameters{
    .state_bits = 512,
    .lanes = 8,
    .max_message_bytes = 262144,
    .rounds = 12,
    .batch = 2
}>;
static_assert(X::parallel_states == 16);
static_assert(X::batch_bytes == 1024);
```

Użyj `X::encrypt`, `X::decrypt` lub `X::prepared_key`. Domyślna konfiguracja jest dostępna jako `xrans::defaults`.

| Parametr | Dozwolone wartości | Domyślnie |
|---|---|---|
| `state_bits` | 512, 1024, 1536, 2048 | 512 |
| `lanes` | 1, 2, 4, 8 | 8 dla AVX-512F, 4 dla AVX2, poza tym 2 |
| `max_message_bytes` | 0 do SIZE_MAX | SIZE_MAX |
| `rounds` | 4 do 24 | 12 |
| `allow_reduced_rounds` | `true` wymagane poniżej 12 rund | `false` |
| `batch` | 1 lub 2, dodatkowo 4 dla 512 bitów. Przy `lanes=1` wyłącznie 1 | 2 dla 512 bitów i `lanes>1`, poza tym 1 |

Zmiana `state_bits` lub `rounds` zmienia strumień. Parametry `lanes` i `batch` określają liczbę równolegle przetwarzanych stanów i nie zmieniają wyniku. Dla pełnej partii `batch_bytes = (state_bits / 8) * lanes * batch`.
