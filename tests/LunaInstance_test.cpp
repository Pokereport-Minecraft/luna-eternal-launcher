// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Luna Eternal - Minecraft Launcher
 *  Copyright (C) 2026 PokeReport: Luna Eternal
 */

#include <QTest>
#include <QTemporaryDir>
#include <QFile>
#include <settings/INISettingsObject.h>

#include <luna/LunaInstance.h>
#include <luna/LunaManifest.h>

// ⚠ NADA DE LITERALES EN BRUTO. `moc` no los parsea y deja de ver la clase con
//   Q_OBJECT; el enlazado muere con simbolos sin resolver que no dicen por que.
namespace {

QByteArray conFabric()
{
    return QByteArray(
        "{"
        "  \"minecraft\": \"1.21.1\","
        "  \"fabricLoader\": \"0.19.3\","
        "  \"files\": ["
        "    {"
        "      \"path\": \"mods/x.jar\","
        "      \"sha1\": \"aa\","
        "      \"url\": \"https://u/x.jar\""
        "    }"
        "  ]"
        "}");
}

QByteArray sinFabric()
{
    return QByteArray(
        "{"
        "  \"minecraft\": \"1.21.1\","
        "  \"files\": ["
        "    {"
        "      \"path\": \"mods/x.jar\","
        "      \"sha1\": \"aa\","
        "      \"url\": \"https://u/x.jar\""
        "    }"
        "  ]"
        "}");
}

QByteArray sinMinecraft()
{
    return QByteArray(
        "{"
        "  \"fabricLoader\": \"0.19.3\","
        "  \"files\": ["
        "    {"
        "      \"path\": \"mods/x.jar\","
        "      \"sha1\": \"aa\","
        "      \"url\": \"https://u/x.jar\""
        "    }"
        "  ]"
        "}");
}

}  // namespace

class LunaInstanceTest : public QObject {
    Q_OBJECT
   private slots:

    void test_lasVersionesSalenDelManifiesto()
    {
        // ⚠ NO SE ESCRIBEN A MANO EN NINGUN SITIO. Ya costo una vez: la version
        //   del cargador estaba puesta a mano, caduco en silencio y el pack
        //   generado no arrancaba.
        auto m = Luna::parseManifest(conFabric());
        QVERIFY(m.isValid());

        auto v = Luna::versionsFor(m);
        QVERIFY(v.isValid());
        QVERIFY(v.hasLoader());
        QCOMPARE(v.minecraft, QStringLiteral("1.21.1"));
        QCOMPARE(v.loaderVersion, QStringLiteral("0.19.3"));
        QCOMPARE(v.loaderUid, QStringLiteral("net.fabricmc.fabric-loader"));
    }

    void test_sinCargadorSigueSiendoValido()
    {
        // Un pack sin Fabric es raro, pero no es un error.
        auto v = Luna::versionsFor(Luna::parseManifest(sinFabric()));
        QVERIFY(v.isValid());
        QVERIFY(!v.hasLoader());
        QVERIFY(v.loaderUid.isEmpty());
    }

    void test_sinMinecraftNoSePuedeCrear()
    {
        // Mejor decirlo aqui que dejar una instancia a medias que no arranca.
        auto v = Luna::versionsFor(Luna::parseManifest(sinMinecraft()));
        QVERIFY(!v.isValid());
        QCOMPARE(Luna::makeCreationTask(Luna::parseManifest(sinMinecraft())), nullptr);
    }

    void test_manifiestoInvalidoNoCreaNada()
    {
        QCOMPARE(Luna::makeCreationTask(Luna::Manifest{}), nullptr);
    }

    void test_versionEnvueltaDevuelveSuCadena()
    {
        // El sistema de componentes solo pide descriptor(); resolver de verdad
        // ocurre al arrancar. Por eso no hace falta cargar las listas por red.
        Luna::PlainVersion v(QStringLiteral("1.21.1"));
        QCOMPARE(v.descriptor(), QStringLiteral("1.21.1"));
        QCOMPARE(v.name(), QStringLiteral("1.21.1"));
        QVERIFY(v.typeString().isEmpty());
    }

    void test_hayUnSoloNombreDeInstancia()
    {
        QVERIFY(!Luna::instanceName().isEmpty());
        QCOMPARE(Luna::instanceName(), QStringLiteral("PokeReport Network"));
    }

    // ⚠⚠ EL NOMBRE VIEJO TIENE QUE SEGUIR RECONOCIENDOSE (MARCA-001).
    //
    //    `findInstance()` busca POR NOMBRE. Si esta lista se vacia o pierde
    //    «Luna Eternal», el launcher deja de encontrar la instancia que la
    //    gente ya tiene y le crea una SEGUNDA al lado: 450 MB otra vez, y sus
    //    partidas con pinta de haberse perdido.
    //
    //    Y no puede contener el nombre de AHORA: `findInstance` mira primero
    //    el actual, asi que tenerlo tambien aqui seria codigo muerto que
    //    ademas sugiere que el renombrado se aplica a si mismo.
    void test_losNombresViejosNoSePierden()
    {
        const auto antiguos = Luna::instanceNamesAntiguos();
        QVERIFY(!antiguos.isEmpty());
        QVERIFY(antiguos.contains(QStringLiteral("Luna Eternal")));
        QVERIFY(!antiguos.contains(Luna::instanceName()));
        for (const auto& n : antiguos) {
            QVERIFY(!n.isEmpty());
        }
    }

    void test_memorySelectionReplacesStaleInstanceOverrideAndPersists()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        INISettingsObject global(dir.filePath("global.cfg"));
        global.registerSetting("MinMemAlloc",512);
        global.registerSetting("MaxMemAlloc",8192);
        const QString path=dir.filePath("instance.cfg");
        { QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly)); file.write("[General]\nConfigVersion=1.3\nOverrideMemory=true\nMaxMemAlloc=4096\nMinMemAlloc=512\nname=PokeReport Network\n[UI]\nMaxMemAlloc=8192\n"); }
        auto load=[&](INISettingsObject& settings){
            auto gate=settings.registerSetting("OverrideMemory",false);
            settings.registerOverride(global.getSetting("MinMemAlloc"),gate);
            settings.registerOverride(global.getSetting("MaxMemAlloc"),gate);
        };
        {
            INISettingsObject instance(path);load(instance);
            QCOMPARE(instance.get("MaxMemAlloc").toInt(),4096);
            QVERIFY(Luna::followGlobalMemory(Luna::instanceName(),&instance));
            QCOMPARE(instance.get("MaxMemAlloc").toInt(),8192);
            const auto args=Luna::memoryArguments(instance.get("MinMemAlloc").toInt(),instance.get("MaxMemAlloc").toInt());
            QCOMPARE(args,QStringList({"-Xms512m","-Xmx8192m"}));
            QVERIFY(!Luna::followGlobalMemory(Luna::instanceName(),&instance));
            global.set("MaxMemAlloc",6144);
            QCOMPARE(instance.get("MaxMemAlloc").toInt(),6144);
        }
        INISettingsObject reloaded(path);load(reloaded);
        QVERIFY(!reloaded.get("OverrideMemory").toBool());
        QCOMPARE(reloaded.get("MaxMemAlloc").toInt(),6144);
    }

    void test_unmanagedInstanceKeepsItsOwnMemory()
    {
        QTemporaryDir dir;
        INISettingsObject instance(dir.filePath("other.cfg"));
        instance.registerSetting("OverrideMemory",true);
        instance.registerSetting("MaxMemAlloc",4096);
        QVERIFY(!Luna::followGlobalMemory("Another pack",&instance));
        QVERIFY(instance.get("OverrideMemory").toBool());
        QCOMPARE(instance.get("MaxMemAlloc").toInt(),4096);
        QVERIFY(Luna::isManagedInstanceName("Luna Eternal"));
        QVERIFY(!Luna::followGlobalMemory(Luna::instanceName(),nullptr));
    }

    void test_memoryArgumentOrderAndExactEightGiB()
    {
        QCOMPARE(Luna::memoryArguments(8192,512),QStringList({"-Xms512m","-Xmx8192m"}));
        QCOMPARE(Luna::memoryArguments(8192,8192),QStringList({"-Xms8192m","-Xmx8192m"}));
    }
};

QTEST_GUILESS_MAIN(LunaInstanceTest)

#include "LunaInstance_test.moc"
