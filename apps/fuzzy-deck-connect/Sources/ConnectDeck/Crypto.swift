import Foundation
import Security
import CryptoKit
import CommonCrypto

/// Chiffrement du coffre : clé dérivée du mot de passe maître (PBKDF2-HMAC-SHA256) + AES-256-GCM.
enum VaultCrypto {
    static let defaultIterations = 600_000

    static func randomBytes(_ n: Int) -> Data {
        var b = [UInt8](repeating: 0, count: n)
        _ = SecRandomCopyBytes(kSecRandomDefault, n, &b)
        return Data(b)
    }

    static func deriveKey(password: String, salt: Data, iterations: Int) -> SymmetricKey? {
        var derived = [UInt8](repeating: 0, count: 32)
        let saltBytes = [UInt8](salt)
        let status = CCKeyDerivationPBKDF(CCPBKDFAlgorithm(kCCPBKDF2),
                                          password, password.utf8.count,
                                          saltBytes, saltBytes.count,
                                          CCPseudoRandomAlgorithm(kCCPRFHmacAlgSHA256),
                                          UInt32(iterations),
                                          &derived, derived.count)
        return status == Int32(kCCSuccess) ? SymmetricKey(data: derived) : nil
    }
}
