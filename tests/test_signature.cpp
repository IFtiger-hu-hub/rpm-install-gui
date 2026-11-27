#include "core/signature.hpp"

#include <QtTest>

using rpm_gui::SignatureLevel;
using rpm_gui::SignatureReport;
using rpm_gui::parseChecksigOutput;

class TestSignature : public QObject {
    Q_OBJECT

private slots:
    void trustedSignedPackage() {
        const QString output = QStringLiteral(
            "/tmp/example.rpm:\n"
            "    Header V3 RSA/SHA512 Signature, key ID 29b700a4: OK\n"
            "    Header SHA256 digest: OK\n"
            "    Header SHA1 digest: OK\n"
            "    Payload SHA256 digest: OK\n"
            "    V3 RSA/SHA512 Signature, key ID 29b700a4: OK\n"
            "    MD5 digest: OK\n");
        const SignatureReport report = parseChecksigOutput(output, 0);
        QCOMPARE(report.level, SignatureLevel::Trusted);
        QCOMPARE(report.keyIds, QStringList{QStringLiteral("29b700a4")});
        QVERIFY(!report.needsIgnoreConfirmation());
        QVERIFY(!report.isBlocked());
    }

    void nokeyPackage() {
        const QString output = QStringLiteral(
            "/tmp/thirdparty.rpm:\n"
            "    Header V4 RSA/SHA256 Signature, key ID deadbeef: NOKEY\n"
            "    Header SHA256 digest: OK\n"
            "    Payload SHA256 digest: OK\n"
            "    V4 RSA/SHA256 Signature, key ID deadbeef: NOKEY\n");
        const SignatureReport report = parseChecksigOutput(output, 1);
        QCOMPARE(report.level, SignatureLevel::NoKey);
        QCOMPARE(report.keyIds, QStringList{QStringLiteral("deadbeef")});
        QVERIFY(report.needsIgnoreConfirmation());
        QVERIFY(!report.isBlocked());
    }

    void unsignedPackageWithOkDigests() {
        const QString output = QStringLiteral(
            "/tmp/unsigned.rpm:\n"
            "    Header SHA256 digest: OK\n"
            "    Header SHA1 digest: OK\n"
            "    Payload SHA256 digest: OK\n"
            "    MD5 digest: OK\n");
        const SignatureReport report = parseChecksigOutput(output, 0);
        QCOMPARE(report.level, SignatureLevel::Unsigned);
        QVERIFY(report.keyIds.isEmpty());
        QVERIFY(report.needsIgnoreConfirmation());
        QVERIFY(!report.isBlocked());
    }

    void corruptedDigestBlocksInstall() {
        const QString output = QStringLiteral(
            "/tmp/broken.rpm:\n"
            "    Header V4 RSA/SHA256 Signature, key ID 29b700a4: OK\n"
            "    Header SHA256 digest: OK\n"
            "    Payload SHA256 digest: BAD (Expected abc != def)\n");
        const SignatureReport report = parseChecksigOutput(output, 1);
        QCOMPARE(report.level, SignatureLevel::Corrupted);
        QVERIFY(report.isBlocked());
        QVERIFY(!report.needsIgnoreConfirmation());
    }

    void corruptedSignatureNotOk() {
        const QString output = QStringLiteral(
            "/tmp/tampered.rpm:\n"
            "    Header V4 RSA/SHA256 Signature, key ID 12345678: BAD\n"
            "    Header SHA256 digest: NOT OK\n");
        const SignatureReport report = parseChecksigOutput(output, 1);
        QCOMPARE(report.level, SignatureLevel::Corrupted);
        QVERIFY(report.isBlocked());
    }

    void unknownErrorOutput() {
        const SignatureReport report = parseChecksigOutput(QStringLiteral("unexpected rpm error"), 2);
        QCOMPARE(report.level, SignatureLevel::Unknown);
        QVERIFY(report.needsIgnoreConfirmation());
    }
};

QTEST_MAIN(TestSignature)
#include "test_signature.moc"
