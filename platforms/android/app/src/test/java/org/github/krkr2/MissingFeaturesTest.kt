package org.github.krkr2

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import java.nio.file.Files
import java.util.zip.ZipEntry
import java.util.zip.ZipFile
import java.util.zip.ZipOutputStream

class MissingFeaturesTest {
    private val required = """{"kind":"member","name":"newline","owner":"TextRenderBase","script":"multilang.tjs","line":68,"optional":false}"""
    private val optional = """{"kind":"plugin","name":"extra.dll","optional":true}"""

    private fun withDirectory(block: (File) -> Unit) {
        val directory = Files.createTempDirectory("missing").toFile()
        try {
            block(directory)
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun parsesAndFormatsValidLines() {
        val items = parseMissingItems("$required\n$optional\n")
        assertEquals(MissingItem("member", "newline", "TextRenderBase", "multilang.tjs", 68), items[0])
        assertEquals("TextRenderBase.newline · member · multilang.tjs:68", formatMissingItem(items[0]))
        assertEquals(MissingItem("plugin", "extra.dll", optional = true), items[1])
        assertEquals("extra.dll · plugin", formatMissingItem(items[1]))
    }

    @Test
    fun ignoresPartialAndMalformedLines() {
        val text = "garbage\n{}\n{\"kind\":\"plugin\"}\n{\"name\":\"x\",}}\n$required\n" +
            required.dropLast(9)
        assertEquals(1, parseMissingItems(text).size)
    }

    @Test
    fun keepsUnknownKindsAndMissingOptionalFields() {
        val item = parseMissingItems("""{"kind":"shader","name":"blur"}""").single()
        assertEquals(MissingItem("shader", "blur"), item)
        assertEquals("blur · shader", formatMissingItem(item))
    }

    @Test
    fun announcesOnlyFreshReportsWithRequiredItems() = withDirectory { directory ->
        assertNull(missingNotice(directory, 0L))
        val file = File(directory, MISSING_FILE)
        file.writeText("")
        assertNull(missingNotice(directory, 0L))
        file.writeText("$optional\n")
        assertNull(missingNotice(directory, 0L))
        assertEquals(1, loadMissingItems(directory).size)
        file.writeText("$optional\n$required\n")
        assertTrue(file.setLastModified(10_000L))
        assertNotNull(missingNotice(directory, 10_000L))
        assertNull(missingNotice(directory, 20_000L))
    }

    @Test
    fun separatesPluginsThatAreOnlyLoaded() = withDirectory { directory ->
        val plugin = """{"kind":"plugin","name":"effect.dll","optional":false,"provides":["Echo","Delay"]}"""
        val use = """{"kind":"member","name":"Echo","owner":"WaveSoundBuffer","optional":false}"""
        val loaded = parseMissingItems("$plugin\n$optional")
        assertEquals(listOf("effect.dll"), MissingGroups(loaded).unused.map { it.name })
        assertTrue(MissingGroups(loaded).required.isEmpty())
        assertTrue(missingReport("Game", "1.0", loaded).contains("Loaded, but not used so far:\neffect.dll"))
        val file = File(directory, MISSING_FILE)
        file.writeText("$plugin\n$optional\n")
        assertNull(missingNotice(directory, 0L))

        file.writeText("$plugin\n$optional\n$use\n")
        val used = MissingGroups(requireNotNull(missingNotice(directory, 0L)))
        assertTrue(used.unused.isEmpty())
        assertEquals(listOf("effect.dll", "Echo"), used.required.map { it.name })
    }

    @Test
    fun capsItemsAndBytes() = withDirectory { directory ->
        assertEquals(MISSING_MAX_ITEMS, parseMissingItems("$required\n".repeat(600)).size)
        val padding = " ".repeat(MISSING_MAX_BYTES)
        File(directory, MISSING_FILE).writeText("$required\n$padding\n$optional\n")
        assertEquals(1, loadMissingItems(directory).size)
    }

    @Test
    fun ignoresSymlinks() = withDirectory { directory ->
        val target = File(directory, "target").apply { writeText(required) }
        Files.createSymbolicLink(File(directory, MISSING_FILE).toPath(), target.toPath())
        assertTrue(loadMissingItems(directory).isEmpty())
        assertNull(missingNotice(directory, 0L))
    }

    @Test
    fun reportListsRequiredBeforeOptional() {
        val report = missingReport("Game", "1.0", parseMissingItems("$optional\n$required"))
        assertEquals(
            "KrKr2 missing features\nGame: Game\nVersion: 1.0\n\n" +
                "TextRenderBase.newline · member · multilang.tjs:68\n\nOptional:\nextra.dll · plugin",
            report,
        )
    }

    @Test
    fun addsReportToDiagnosticArchive() = withDirectory { directory ->
        val source = File(directory, "source.zip")
        val destination = File(directory, "destination.zip")
        ZipOutputStream(source.outputStream()).use {
            it.putNextEntry(ZipEntry("manifest.json"))
            it.write("{}".toByteArray())
        }
        assertFalse(addMissingReport(source, destination, directory))
        File(directory, MISSING_FILE).writeText(required)
        assertTrue(addMissingReport(source, destination, directory))
        ZipFile(destination).use { zip ->
            assertNotNull(zip.getEntry("manifest.json"))
            val entry = zip.getEntry("logs/$MISSING_FILE")
            assertEquals(required, zip.getInputStream(entry).reader().readText())
        }
    }
}
