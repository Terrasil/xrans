# XRANS

XRANS is an experimental, header-only stream cipher for C++23 and C++26. It processes independent blocks in parallel to help compilers auto-vectorize the code and exploit instruction-level parallelism across platforms. The core operates on caller-provided buffers without allocating memory on the heap.

You can configure the state size, round count, and degree of parallelism at compile time.

> [!WARNING]
> **Use XRANS only for research with synthetic data.** The 4-round and 5-round variants leak information about the plaintext. The security of variants with 6 to 24 rounds remains unverified. The default configuration uses a 512-bit state and 12 rounds as a benchmark baseline.
>
> XRANS provides no authentication. Flipping a ciphertext bit flips the corresponding plaintext bit after decryption. `decrypt` cannot detect tampering, an incorrect key, or an incorrect nonce.

## Quick start

Add the `include` directory to your compiler's header search path. Include `<xrans.hpp>` for the core API and `<xrans/random.hpp>` for optional key and nonce generation.

The example encrypts a 4 KiB message into a separate buffer, decrypts it in place, and checks that the result matches the original input.

```cpp
#include <xrans.hpp>
#include <xrans/random.hpp>
#include <array>
#include <cstddef>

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

Save the example as `main.cpp` alongside the `include` directory. To build it with GCC on x86-64 and tune it for the local CPU, run

```sh
g++ -std=c++23 -O3 -march=native -mtune=native -mprefer-vector-width=512 -fvect-cost-model=unlimited -fsched-pressure -frename-registers -Iinclude main.cpp -o example
```

On Windows with MinGW-w64, append `-lbcrypt` when using the optional random number generator. The core requires no additional libraries.

Use consistent target architecture flags across all translation units. If you distribute binaries to other machines, choose an instruction set supported by the target CPUs.

## Keys and nonces

Keys and nonces are each 32 bytes long. You can construct `xrans::key` and `xrans::nonce` from a `std::array<std::byte, 32>` or generate them with `xrans::generate_key()` and `xrans::generate_nonce()`. Both functions use the operating system's random number generator and return an empty `std::optional` if it is unavailable or fails.

Keep the key secret. You can store the nonce alongside the ciphertext.

**Use a unique nonce for every encryption under the same key.** Each call starts at block zero, including calls that encrypt successive chunks of the same file. XRANS does not track previously used nonces. Reusing a key and nonce pair repeats the keystream and reveals the XOR of the two plaintexts.

For decryption, use the same key, nonce, state size, and round count as for encryption.

## API

| Operation | In place | Separate buffers |
|---|---|---|
| Encrypt | `xrans::encrypt(data, key, nonce)` | `xrans::encrypt(src, dst, key, nonce)` |
| Decrypt | `xrans::decrypt(data, key, nonce)` | `xrans::decrypt(src, dst, key, nonce)` |

The source type is `std::span<const std::byte>`. Writable buffers use `std::span<std::byte>`.

- Output length equals input length. Empty messages and partial blocks are supported.
- If the destination is larger than the input, the remaining bytes stay unchanged.
- If both buffers start at the same address, the operation runs in place. Other overlaps between the source and the output range are rejected.
- The functions return `false` for invalid buffer overlap, insufficient destination space, or a message exceeding the configured size limit. A return value of `true` means only that the operation completed.

### Reusing a prepared key

To process multiple messages with the same key, construct `xrans::prepared_key ctx{k}` once from an `xrans::key` object named `k`. Call `ctx.encrypt(data, nonce)` or `ctx.decrypt(data, nonce)` for in-place operations. The separate-buffer overloads take `(src, dst, nonce)`.

## Compile-time configuration

The following example limits each message to 256 KiB and processes 16 independent states per full batch.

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

Use `X::encrypt`, `X::decrypt`, or `X::prepared_key` to apply this configuration. The default configuration is available as `xrans::defaults`.

| Parameter | Allowed values | Default |
|---|---|---|
| `state_bits` | 512, 1024, 1536, 2048 | 512 |
| `lanes` | 1, 2, 4, 8 | 8 with AVX-512F, 4 with AVX2, otherwise 2 |
| `max_message_bytes` | 0 through `SIZE_MAX` | `SIZE_MAX` |
| `rounds` | 4 through 24 | 12 |
| `allow_reduced_rounds` | `true` or `false`. Set to `true` for fewer than 12 rounds. | `false` |
| `batch` | 1 or 2, plus 4 for a 512-bit state. Only 1 is allowed when `lanes == 1`. | 2 for a 512-bit state with `lanes > 1`, otherwise 1 |

Changing `state_bits` or `rounds` changes the keystream. Changing `lanes` or `batch` affects how many states the implementation processes in parallel while preserving the output.

A full batch contains `lanes * batch` states and processes `(state_bits / 8) * lanes * batch` bytes.
