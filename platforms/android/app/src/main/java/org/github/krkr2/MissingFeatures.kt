package org.github.krkr2

import org.json.JSONException
import org.json.JSONObject
import java.io.File
import java.io.IOException
import java.nio.file.Files
import java.util.zip.ZipEntry
import java.util.zip.ZipFile
import java.util.zip.ZipOutputStream

const val MISSING_FILE = "krkr.missing.jsonl"
const val MISSING_MAX_BYTES = 256 * 1024
const val MISSING_MAX_ITEMS = 500

data class MissingItem(
    val kind: String,
    val name: String,
    val owner: String? = null,
    val script: String? = null,
    val line: Int? = null,
    val optional: Boolean = false,
    val provides: List<String> = emptyList(),
)

// unused: plugins the game loads without having asked for anything they provide.
class MissingGroups(items: List<MissingItem>) {
    val optional = items.filter { it.optional }
    val unused: List<MissingItem>
    val required: List<MissingItem>

    init {
        val members = items.filter { it.kind == "member" }.map { it.name }.toSet()
        val (unused, required) = items.filter { !it.optional }
            .partition { it.provides.isNotEmpty() && it.provides.none(members::contains) }
        this.unused = unused
        this.required = required
    }
}

// The engine may be killed mid-write, so anything incomplete is skipped.
fun parseMissingItems(text: String): List<MissingItem> = text.lineSequence()
    .mapNotNull { parseMissingItem(it.trim()) }
    .take(MISSING_MAX_ITEMS)
    .toList()

private fun parseMissingItem(line: String): MissingItem? {
    if (!line.startsWith("{") || !line.endsWith("}")) return null
    return try {
        val json = JSONObject(line)
        fun text(key: String) = (json.opt(key) as? String)?.takeIf { it.isNotEmpty() }
        MissingItem(
            kind = text("kind") ?: return null,
            name = text("name") ?: return null,
            owner = text("owner"),
            script = text("script"),
            line = (json.opt("line") as? Number)?.toInt(),
            optional = json.optBoolean("optional", false),
            provides = json.optJSONArray("provides")
                ?.let { names -> List(names.length()) { names.optString(it) } }.orEmpty(),
        )
    } catch (_: JSONException) {
        null
    }
}

private fun missingFile(directory: File): File? =
    File(directory, MISSING_FILE).takeIf { it.isFile && !Files.isSymbolicLink(it.toPath()) }

private fun readMissingBytes(file: File): ByteArray = file.inputStream().use { input ->
    val buffer = ByteArray(MISSING_MAX_BYTES)
    var size = 0
    while (size < buffer.size) {
        val count = input.read(buffer, size, buffer.size - size)
        if (count < 0) break
        size += count
    }
    buffer.copyOf(size)
}

fun loadMissingItems(directory: File): List<MissingItem> {
    val file = missingFile(directory) ?: return emptyList()
    return try {
        parseMissingItems(readMissingBytes(file).toString(Charsets.UTF_8))
    } catch (_: IOException) {
        emptyList()
    }
}

// The report to announce after a launch: written since then and with a required item.
fun missingNotice(directory: File, launchTime: Long): List<MissingItem>? {
    val file = missingFile(directory) ?: return null
    if (file.lastModified() < launchTime) return null
    return loadMissingItems(directory).takeIf { MissingGroups(it).required.isNotEmpty() }
}

// Identifies an item across sessions; the place that asked for it may differ.
fun missingKey(item: MissingItem): String = "${item.kind}:${item.owner.orEmpty()}.${item.name}"

fun formatMissingItem(item: MissingItem, kindLabel: String = item.kind): String = buildString {
    item.owner?.let { append(it).append('.') }
    append(item.name).append(" · ").append(kindLabel)
    item.script?.let { script ->
        append(" · ").append(script)
        item.line?.let { append(':').append(it) }
    }
}

fun missingReport(gameName: String, version: String, items: List<MissingItem>): String = buildString {
    append("KrKr2 missing features\nGame: ").append(gameName).append("\nVersion: ").append(version).append('\n')
    val groups = MissingGroups(items)
    groups.required.forEach { append('\n').append(formatMissingItem(it)) }
    fun section(title: String, items: List<MissingItem>) {
        if (items.isEmpty()) return
        append("\n\n").append(title).append(':')
        items.forEach { append('\n').append(formatMissingItem(it)) }
    }
    section("Loaded, but not used so far", groups.unused)
    section("Optional", groups.optional)
}

// The native exporter only packs console logs, so the report is added to its archive here.
fun addMissingReport(source: File, destination: File, directory: File): Boolean {
    val report = missingFile(directory) ?: return false
    ZipFile(source).use { zip ->
        ZipOutputStream(destination.outputStream()).use { output ->
            for (entry in zip.entries()) {
                output.putNextEntry(ZipEntry(entry.name))
                zip.getInputStream(entry).use { it.copyTo(output) }
                output.closeEntry()
            }
            output.putNextEntry(ZipEntry("logs/$MISSING_FILE"))
            output.write(readMissingBytes(report))
            output.closeEntry()
        }
    }
    return true
}
