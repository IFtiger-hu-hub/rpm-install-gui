#include "helper/helper_lib.hpp"

#include <QtTest>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

class TestHelperSecurity : public QObject {
    Q_OBJECT

private slots:
    void rejectsInvalidPathsAndInputs() {
        QTemporaryDir tmpDir;
        QVERIFY(tmpDir.isValid());
        const fs::path root(tmpDir.path().toStdString());

        const fs::path wrongExt = root / "pkg.tar.gz";
        {
            std::ofstream ofs(wrongExt, std::ios::binary);
            ofs.write(reinterpret_cast<const char*>(rpm_helper::kRpmMagic.data()), 4);
            ofs << std::string(16, '\0');
        }
        QVERIFY_EXCEPTION_THROWN(
            rpm_helper::validateTargetPaths({wrongExt.string()}),
            rpm_helper::HelperValidationError);

        const fs::path badMagic = root / "fake.rpm";
        {
            std::ofstream ofs(badMagic, std::ios::binary);
            ofs << "#!/bin/sh\n";
        }
        QVERIFY_EXCEPTION_THROWN(
            rpm_helper::validateTargetPaths({badMagic.string()}),
            rpm_helper::HelperValidationError);

        QVERIFY_EXCEPTION_THROWN(
            rpm_helper::validateTargetPaths({root.string()}),
            rpm_helper::HelperValidationError);

        QVERIFY_EXCEPTION_THROWN(
            rpm_helper::validateTargetPaths({(root / "missing.rpm").string()}),
            rpm_helper::HelperValidationError);

        const std::string withNull = std::string("/tmp/evil") + '\0' + ".rpm";
        QVERIFY_EXCEPTION_THROWN(
            rpm_helper::validateTargetPaths({withNull}),
            rpm_helper::HelperValidationError);
    }

    void rejectsBadFlagsAndBackends() {
        QVERIFY_EXCEPTION_THROWN(
            rpm_helper::parseHelperArgs({"--backend", "dnf", "/tmp/a.rpm"}),
            rpm_helper::HelperValidationError);
        QVERIFY_EXCEPTION_THROWN(
            rpm_helper::parseHelperArgs({"--evil-flag", "/tmp/a.rpm"}),
            rpm_helper::HelperValidationError);
        QVERIFY_EXCEPTION_THROWN(
            rpm_helper::parseHelperArgs({"--allow-unsigned"}),
            rpm_helper::HelperValidationError);
    }

    void buildsSafeZypperCommandWithNoRefreshAndDoubleDash() {
        QTemporaryDir tmpDir;
        QVERIFY(tmpDir.isValid());
        const fs::path rpmFile = fs::path(tmpDir.path().toStdString()) / "-leading-dash.rpm";
        {
            std::ofstream ofs(rpmFile, std::ios::binary);
            ofs.write(reinterpret_cast<const char*>(rpm_helper::kRpmMagic.data()), 4);
            ofs << std::string(32, '\0');
        }

        const rpm_helper::HelperArgs parsed = rpm_helper::parseHelperArgs({
            "--allow-unsigned",
            "--allow-downgrade",
            "--force",
            "--no-refresh",
            "--",
            rpmFile.string(),
            rpmFile.string(),
        });
        const std::vector<std::string> validated = rpm_helper::validateTargetPaths(parsed.files);
        QCOMPARE(validated.size(), std::size_t{1});

        const std::vector<std::string> cmd =
            rpm_helper::buildZypperCommand(validated, parsed, "/usr/bin/zypper");

        auto findIdx = [&](const std::string& flag) -> int {
            for (std::size_t i = 0; i < cmd.size(); ++i) {
                if (cmd[i] == flag) {
                    return static_cast<int>(i);
                }
            }
            return -1;
        };

        const int noRefreshIdx = findIdx("--no-refresh");
        const int installIdx = findIdx("install");
        const int doubleDashIdx = findIdx("--");
        QVERIFY(noRefreshIdx >= 0);
        QVERIFY(installIdx > noRefreshIdx);
        QVERIFY(findIdx("--allow-unsigned-rpm") > installIdx);
        QVERIFY(findIdx("--allow-downgrade") > installIdx);
        QVERIFY(findIdx("--force") > installIdx);
        QVERIFY(doubleDashIdx > installIdx);
        QCOMPARE(cmd[static_cast<std::size_t>(doubleDashIdx + 1)], validated[0]);
        QVERIFY(findIdx("--non-interactive") >= 0);

        const rpm_helper::HelperArgs interactiveParsed = rpm_helper::parseHelperArgs({
            "--interactive",
            "--",
            rpmFile.string(),
        });
        QVERIFY(interactiveParsed.interactive);
        const std::vector<std::string> interactiveCmd =
            rpm_helper::buildZypperCommand(validated, interactiveParsed, "/usr/bin/zypper");
        bool hasNonInteractive = false;
        bool hasXmlout = false;
        for (const std::string& item : interactiveCmd) {
            if (item == "--non-interactive") {
                hasNonInteractive = true;
            }
            if (item == "--xmlout") {
                hasXmlout = true;
            }
        }
        QVERIFY(!hasNonInteractive);
        QVERIFY(hasXmlout);
    }
};

QTEST_MAIN(TestHelperSecurity)
#include "test_helper_security.moc"
