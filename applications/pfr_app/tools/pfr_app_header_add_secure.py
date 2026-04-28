import argparse
import hashlib
import secrets
import struct
import zlib
from pathlib import Path

from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import ec, utils
from cryptography.hazmat.primitives.serialization import load_pem_private_key


# BOOT_HASH_ALGO_ID_TYPE in boot.h
HASH_ALGO_ID_MAP = {
    "sm3": 0x01,
    "sha256": 0x02,
    "sha384": 0x03,
}

# BOOT_PUBLIC_KEY_ID_TYPE in boot.h
PUBLIC_KEY_ID_MAP = {
    "p384": 0x05,
    "sm2": 0x07,
}

HEADER_SIGN_SIZE = 96
SIGN_PRI_KEY_SM2_DEFAULT = "B9AB0B828FF68872F21A837FC303668428DEA11DCD1B24429D0C99E24EED83D5"
SIGN_PUB_KEY_SM2_DEFAULT = "B9C9A6E04E9C91F7BA880429273747D7EF5DDEB0BB2FF6317EB00BEF331A83081A6994B8993F3F5D6EADDDB81872266C87C018FB4162F5AF347B483E24620207"


def parse_args():
    parser = argparse.ArgumentParser(
        description="Merge secure header and firmware image with configurable hash/sign."
    )
    parser.add_argument("input", help="Input firmware binary path.")
    parser.add_argument("output", help="Output merged binary path.")
    parser.add_argument(
        "--hash-algo",
        choices=["sha256", "sha384", "sm3"],
        default="sha384",
        help="Hash algorithm used for firmware digest.",
    )
    parser.add_argument(
        "--sign-algo",
        choices=["p384", "sm2"],
        default="p384",
        help="Signature algorithm / private key type.",
    )
    parser.add_argument(
        "--p384-private-key",
        default="rk384_prv.pem",
        help="P384 private key PEM path, required when --sign-algo p384.",
    )
    parser.add_argument(
        "--sm2-private-key-hex",
        default=SIGN_PRI_KEY_SM2_DEFAULT,
        help="SM2 private key in hex, used when --sign-algo sm2.",
    )
    parser.add_argument(
        "--sm2-public-key-hex",
        default=SIGN_PUB_KEY_SM2_DEFAULT,
        help="SM2 public key in hex, used when --sign-algo sm2.",
    )
    parser.add_argument("--version", type=lambda x: int(x, 0), default=0x1)
    parser.add_argument("--offset", type=lambda x: int(x, 0), default=0x100)
    parser.add_argument("--decrypt-key-id", type=int, default=0)
    parser.add_argument("--exe-addr", type=lambda x: int(x, 0), default=0x10000000)
    parser.add_argument("--realtime-decrypt-lock", type=int, default=0)
    parser.add_argument(
        "--no-sign",
        action="store_true",
        help="Disable signature, sign bytes will be filled with 0xFF.",
    )
    return parser.parse_args()


def calc_hash(data: bytes, hash_algo: str) -> bytes:
    if hash_algo == "sha256":
        return hashlib.sha256(data).digest()
    if hash_algo == "sha384":
        return hashlib.sha384(data).digest()
    if hash_algo == "sm3":
        try:
            from gmssl import sm3, func
        except ImportError as exc:
            raise RuntimeError("gmssl is required for sm3 hash.") from exc
        return bytes.fromhex(sm3.sm3_hash(func.bytes_to_list(data)))
    raise ValueError(f"Unsupported hash algorithm: {hash_algo}")


def sign_p384(digest: bytes, hash_algo: str, key_pem_path: str) -> bytes:
    hash_obj = {"sha256": hashes.SHA256(), "sha384": hashes.SHA384()}.get(hash_algo)
    if hash_obj is None:
        raise RuntimeError("P384 signature supports sha256/sha384 only.")

    key_path = Path(key_pem_path)
    if not key_path.exists():
        raise FileNotFoundError(f"P384 private key not found: {key_path}")

    private_key = load_pem_private_key(key_path.read_bytes(), password=None)
    if not isinstance(private_key, ec.EllipticCurvePrivateKey):
        raise RuntimeError("Provided private key is not an EC key.")
    if not isinstance(private_key.curve, ec.SECP384R1):
        raise RuntimeError("Provided EC key is not P-384 curve.")

    der_sig = private_key.sign(digest, ec.ECDSA(utils.Prehashed(hash_obj)))
    r, s = utils.decode_dss_signature(der_sig)
    # P-384 raw signature: r(48B) || s(48B)
    return r.to_bytes(48, "big") + s.to_bytes(48, "big")


def sign_sm2(digest: bytes, pri_hex: str, pub_hex: str) -> bytes:
    try:
        from gmssl import sm2
    except ImportError as exc:
        raise RuntimeError("gmssl is required for sm2 signature.") from exc

    signer = sm2.CryptSM2(public_key=pub_hex, private_key=pri_hex, mode=1)
    rand_k = secrets.token_hex(32)
    sig_hex = signer.sign(digest, rand_k)
    return bytes.fromhex(sig_hex)


def build_header(image_data: bytes, args) -> bytes:
    test_word0 = 0xA5A53C3C
    test_word1 = 0x5A5AC3C3
    length = len(image_data)
    public_key_id = 7
    hash_algo_id = HASH_ALGO_ID_MAP[args.hash_algo]
    iv_bytes = bytes([0xFF] * 16)
    encrypt_key = bytes([0xFF] * 112)

    if args.no_sign:
        sign = bytes([0xFF] * HEADER_SIGN_SIZE)
        print("Signature disabled: sign field set to 0xFF.")
    else:
        digest = calc_hash(image_data, args.hash_algo)
        print(f"hash({args.hash_algo}): 0x{digest.hex()}")
        if args.sign_algo == "p384":
            sign_raw = sign_p384(digest, args.hash_algo, args.p384_private_key)
        else:
            sign_raw = sign_sm2(digest, args.sm2_private_key_hex, args.sm2_public_key_hex)

        if len(sign_raw) > HEADER_SIGN_SIZE:
            raise RuntimeError(
                f"Signature length {len(sign_raw)} exceeds header sign field "
                f"{HEADER_SIGN_SIZE} bytes."
            )
        sign = sign_raw.ljust(HEADER_SIGN_SIZE, b"\xFF")
        print(f"signature({args.sign_algo}): 0x{sign_raw.hex()}")
        print(f"public_key_id: {public_key_id}, hash_algo_id: {hash_algo_id}")

    image_header = struct.pack(
        "5I",
        test_word0,
        test_word1,
        args.offset,
        length,
        args.version,
    )
    image_header += struct.pack(
        "4B",
        args.decrypt_key_id,
        public_key_id,
        hash_algo_id,
        args.realtime_decrypt_lock,
    )
    image_header += iv_bytes
    image_header += encrypt_key
    image_header += sign
    image_header += struct.pack("I", args.exe_addr)
    image_header += struct.pack("I", zlib.crc32(image_header))
    return image_header


def main():
    args = parse_args()
    image_data = Path(args.input).read_bytes()
    image_header = build_header(image_data, args)
    Path(args.output).write_bytes(image_header + image_data)
    print(f"Output written: {args.output}")


if __name__ == "__main__":
    main()
