package com.bitprism16.dualscreen

import java.security.MessageDigest

/** Includes headers and trainer. A borrowed mapper or translated dump needs its own entry. */
object CompanionRevision {
    const val ASSET = "db/companion_revisions.tsv"

    fun find(system: String, data: ByteArray, entries: Sequence<String>): String? {
        if (system != "NES" && system != "SNES") return null
        val key = MessageDigest.getInstance("SHA-1").digest(data).joinToString("") { "%02x".format(it) }
        return entries.map { it.split('\t') }
            .filter { it.size == 3 && it[0] == system && it[1] == key }
            .singleOrNull()?.get(2)?.takeIf { it.matches(Regex("profiles/read_only/[a-z0-9_]+[.]json")) }
    }
}
