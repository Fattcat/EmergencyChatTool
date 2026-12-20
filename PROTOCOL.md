# LoRa Chat protocol

Version 1 (no version field yet; breaking changes will be announced in the changelog).

## Frame

```
 0        1       2     3       4-5    6-7    8-11    12 ...         end-8..end
+--------+-------+-----+-------+------+------+-------+--------------+---------+
| magic  | type  | ttl | flags | src  | dst  |  id   | ciphertext   | GCM tag |
| 0x5A   |       |     | kind  | LE16 | LE16 | LE32  | (0..120 B)   | 8 bytes |
+--------+-------+-----+-------+------+------+-------+--------------+---------+
```

* `src` / `dst`: 16-bit device IDs. `dst = 0xFFFF` is broadcast (only used by `HELLO`).
* `id`: per-sender counter, persisted in flash, never reused. It is also the GCM nonce.
* `ttl`: starts at 4, decremented by every relay. **Not authenticated** (relays must change it).
* Maximum frame: 12 + 120 + 8 = 140 bytes.

### Types

| Value | Name | Payload |
|:---:|---|---|
| 1 | `MSG` | text (kind 0) or a 15-byte `LocPayload` (kinds 1-3) |
| 2 | `ACK_DELIV` | 4 bytes: `id` of the delivered message |
| 3 | `ACK_READ` | 4 bytes: `id` of the message shown on screen |
| 4 | `HELLO` | friend name (1-12 bytes), broadcast |

### Kinds (`flags`)

| Value | Meaning |
|:---:|---|
| 0 | Text message |
| 1 | Location request (ping). Carries the **sender's** position |
| 2 | Location reply |
| 3 | SOS (location, sent to every friend) |

### `LocPayload` (15 bytes, little endian)

| Offset | Size | Field |
|:---:|:---:|---|
| 0 | 4 | latitude × 1e7 (int32) |
| 4 | 4 | longitude × 1e7 (int32) |
| 8 | 2 | altitude in metres (int16) |
| 10 | 1 | satellites |
| 11 | 1 | HDOP × 10 |
| 12 | 2 | age of the fix in seconds when the payload was built |
| 14 | 1 | flags: 1 valid, 2 SOS, 4 stale, 8 altitude valid |

## Cryptography

```
groupKey (32 B) = PBKDF2-HMAC-SHA256(groupCode, salt = "LoRaChat-v1", 10000 iterations)
netKey   (16 B) = HMAC-SHA256(groupKey, "net1")[0..15]                 -> HELLO frames
pairKey  (16 B) = HMAC-SHA256(groupKey, "pair" || min(a,b) || max(a,b))[0..15]   -> MSG and ACK frames
```

* Cipher: **AES-128-GCM**, 8-byte tag.
* Nonce (12 B): `src` (LE16) ‖ `id` (LE32) ‖ 6 zero bytes.
* AAD (11 B): `magic, type, flags, src, dst, id` (everything except `ttl`).
* The group code is normalised to upper case letters and digits. Generated codes use the alphabet `23456789ABCDEFGHJKLMNPQRSTUVWXYZ`, 12 characters (60 bits).
* The counter is stored in NVS. On boot it jumps ahead by 32 so a crash can never cause a nonce reuse.
* **Location retries use a fresh `id`** (and a fresh position). Retries of text messages reuse the same `id` and ciphertext (identical plaintext, so nothing leaks).

> Every member of a group can derive every pair key. Confidentiality is against *outsiders and relays*, not against group members.

## Delivery states

```mermaid
stateDiagram-v2
    [*] --> Pending
    Pending --> AtNode: own frame heard re-broadcast by a relay (implicit ACK)
    Pending --> Delivered: ACK_DELIV
    AtNode --> Delivered: ACK_DELIV
    Delivered --> Seen: ACK_READ
    Pending --> Failed: 4 tries without a result
    AtNode --> Failed: 4 tries without a result
    Failed --> Pending: user taps the bubble
```

* The implicit ACK ("a node has it") is only accepted if the overheard frame is **byte-identical** (except `ttl`) to the frame the device would build itself, so it cannot be spoofed.
* A location **ping** turns green only when a location message actually comes back.
* `ACK_READ` is sent twice (immediately and ~25 s later) in case the first one is lost.
* Retries after 25 s, 50 s, 75 s. Duplicates are re-acknowledged but never shown twice.

## Anti-replay

Each friend has a 64-entry sliding window over the sender's `id`. Frames that are too old or already seen are dropped *after* the authentication tag was verified. Windows are stored in flash.

## Relay

* Any frame not addressed to the device is re-broadcast once if `ttl > 0` and it was not seen in the last 15 s (key = `src`, `id`).
* Delay before relaying: 200-1500 ms, **shorter for weaker signals** (the node farthest from the sender goes first), plus random jitter.
* A relay does not need any key, because it never decrypts.

## Friend discovery

* At boot, after a name change, and periodically (2 min while the friend list is empty, ~30 min otherwise), a device broadcasts `HELLO` encrypted with `netKey`.
* A device that receives a `HELLO` it can authenticate adds the sender to its friend list. If the sender is new it also answers with its own `HELLO` after 1-5 s.

## Radio

| Region | Frequency | Duty cycle limiter | Default power |
|---|---|:---:|:---:|
| EU 868 | 869.525 MHz | 10 % | 14 dBm |
| US 915 | 915.000 MHz | none | 20 dBm |

Bandwidth 125 kHz, coding rate 4/5, sync word `0x12`, preamble 12. Spreading factor 7 / 9 / 11 / 12 (Fast / Balanced / Long / Maximum). After every transmission the device waits `airtime × (100 / duty − 1)` before sending again.

Regulatory values were written from memory. Check your local rules.
