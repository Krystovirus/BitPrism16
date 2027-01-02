// SPDX-License-Identifier: GPL-3.0-only
// Reference tables and RAM conventions from MD Companion. See licenses/sega/MD-Companion.txt.
package com.bitprism16.dualscreen

import java.io.File
import java.security.MessageDigest

data class MdProfile(val id: String, val title: String, val reader: String?, val buttons: List<Pair<String,String>>) {
    companion object {
        const val ASSET = "db/md_companions.tsv"

        // Match the unpacked stream. A translated cartridge or lock-on combination
        // can share the title and serial of a totally different memory layout.
        fun identify(file: File, lines: Sequence<String>): MdProfile? {
            val digest = MessageDigest.getInstance("SHA-1")
            file.inputStream().buffered().use { input ->
                val buf = ByteArray(32768)
                while (true) {
                    val n = input.read(buf)
                    if (n < 0) break
                    digest.update(buf, 0, n)
                }
            }
            return resolve(digest.digest().joinToString("") { "%02x".format(it) }, lines)
        }

        fun resolve(hash: String, lines: Sequence<String>): MdProfile? {
            if (hash.length != 40) return null
            return lines.filterNot { it.startsWith('#') || it.isBlank() }.map { it.split('\t') }
                .filter { it.size >= 4 && hash in it[3].split(',') }.singleOrNull()?.let { row ->
                    val keys = row.drop(4).map { it.substringBefore('=') to it.substringAfter('=') }
                    val reader = row[0].takeIf { hash in row[2].split(',') }
                    MdProfile(row[0], row[1], reader, keys)
                }
        }
    }
}

data class MdStats(val scene: String, val values: List<Pair<String,String>>, val terrain: List<String>? = null)

object MdTelemetry {
    const val SIZE = 65536
    fun decode(reader: String, snapshot: ByteArray?): MdStats? =
        if (snapshot?.size == SIZE) Bus(snapshot).decode(reader) else null

    private class Bus(val ram: ByteArray) {
        fun b(p: Int) = ram[p].toInt() and 255
        fun w(p: Int) = b(p) * 256 + b(p+1)
        fun long(p: Int) = w(p).toLong() * 65536L + w(p+2)
        fun decimal(p: Int): Int {
            val v=b(p)
            return if(v/16<10 && v%16<10) v/16*10+v%16 else -1
        }
        fun digits(p: Int): Int {
            val x=b(p)-48
            val y=b(p+1)-48
            return if(x in 0..9 && y in 0..9) 10*x+y else -1
        }
        fun stats(scene: String, vararg fields: Pair<String, Any>) =
            MdStats(scene,fields.map { it.first to it.second.toString() })

        fun decode(id: String): MdStats? {
            when (id) {
                "sonic_1" -> return sonic(1)
                "sonic_2" -> return sonic(2)
                "sk2" -> return sonic(2, lockOn = true)
                "sonic_3_and_knuckles", "sk" -> return sonic(3)
                "aladdin" -> {
                    val scene = markets[w(0x7264)] ?: return null
                    val hp=b(0xeffa)
                    val max=b(0xeffb)
                    val apples=digits(0xefe0)
                    val gems=digits(0xefe2)
                    val lives=b(0x7e3c)-48
                    if(lives !in 0..9 || max !in 1..16 || hp>max || apples<0 || gems<0) return null
                    return stats(scene,"Здоровье" to "$hp/$max","Жизни" to lives,"Яблоки" to apples,"Камни" to gems)
                }
                "golden_axe" -> {
                    val stage=w(0xfe2c)+1
                    if(stage>8 || b(0xc105) and 2==0 || w(0xc202)<20) return null
                    return axe("$stage",b(0xfe7c),b(0xfe7e),b(0xfe80),b(0xfe34))
                }
                "golden_axe_2" -> {
                    if(w(0x1fec)<4 || b(0x76b)>7) return null
                    return axe((b(0x76b)+1).toString(),b(0x880)-1,b(0x83e),b(0x882),b(0x7e8))
                }
                "golden_axe_3" -> {
                    val stage=axeStages.getOrNull(w(0xc776)) ?: return null
                    if(w(0xdcac)<4 || b(0xc7a4)==0) return null
                    return axe(stage,if(b(0xc8e0)==255) 0 else b(0xc8e0),b(0xc8e6),b(0xc8e4),b(0xc77c))
                }
                "streets_of_rage_2" -> {
                    val hp=w(0xef80)
                    val lives=w(0xef82)
                    if(w(0xfc02) and 0x7fff != 0x14 || w(0xfc18)!=0 || w(0xf082)!=65535 ||
                        hp !in 1..104 || lives>99) return null
                    var score=0
                    for(p in 0xef96..0xef98) {
                        val d=decimal(p)
                        if(d<0) return null
                        score=score*100+d
                    }
                    return stats("Уличный бой","Здоровье" to "$hp/104","Жизни" to lives+1,"Очки" to score)
                }
                "castlevania_bloodlines" -> {
                    val stage=w(0x90ec)+1
                    val area=(if(w(0xfa52)==0x8502) 10 else 0)+w(0xfa54)-0x8501
                    val lives=decimal(0xfb2f)
                    val gems=decimal(0xfb0e)
                    if(w(0x90d0)!=4 || stage>6 || area !in 1..18 || w(0xfa4e)!=0x8501+stage ||
                        w(0xfa50)!=0x851e || lives<0 || gems<0 || w(0x9c10)>80) return null
                    val hero=if(w(0xfb08)==1) "Eric" else "John"
                    return stats("$hero  ·  $stage–$area","Здоровье" to "${w(0x9c10)}/80",
                        "Жизни" to lives,"Камни" to gems,"Очки" to long(0xfb04)*10)
                }
                "shinobi_3" -> {
                    val hp=b(0x37e9)
                    val max=b(0x37e8)
                    val round=b(0x37a6)+1
                    if((b(0x66)!=3 && b(0x66)!=12) || max==0 || hp>max || round>7 || b(0x37e0)>9) return null
                    val stars=if(b(1) and 128!=0) "∞" else w(0x37e2).toString()
                    return stats("Раунд $round","Здоровье" to "$hp/$max","Жизни" to b(0x37e0),
                        "Сюрикены" to stars,"Магия" to b(0x37e6))
                }
                "contra_hard_corps" -> {
                    val hero=heroes.getOrNull(b(0xfa15)) ?: return null
                    if(w(0xa002)!=13 || b(0xa008)!=0 || w(0xfa48)==0 || b(0xfa0c) !in 1..100) return null
                    return stats("$hero  ·  1P","Запас жизней" to b(0xfa0c)-1,"Бомбы" to b(0xfa11),
                        "Продолжения" to (b(0xfa44)-1).coerceAtLeast(0))
                }
                "quackshot" -> {
                    if(w(0xff18) and 0x7fff != 5 || b(0x8f35) !in 1..9 || w(0x8f96)>99 || w(0x8f98)>99) return null
                    return stats(places[b(0x8f35)],"Сила" to w(0x8f96),"Жизни" to w(0x8f98),
                        "Попкорн" to w(0x8f90),"Жвачка" to w(0x8f92))
                }
                "taz_mania" -> {
                    val stage=w(0xd020)
                    if(stage !in 1..18 || w(0xfebe)==704 || b(0xd4bc)>12 || w(0xd45a)>99) return null
                    return stats("Уровень $stage","Здоровье" to "${b(0xd4bc)}/12","Жизни" to w(0xd45a),
                        "Таймер" to w(0xd4ca))
                }
                "tiny_toon_busters_hidden_treasure" -> {
                    val max=w(0xfb0c)
                    if(w(0xf940)>=40 || w(0xa000)==0 || max !in 1..20 || w(0xfb0a)>max || w(0xfb08)>99) return null
                    return stats("В игре","Сердца" to "${w(0xfb0a)}/$max","Жизни" to w(0xfb08))
                }
                "rolo_to_the_rescue" -> {
                    if(w(0xc4e0)!=65535 || w(0xc4e2) !in 1..0xffec || b(0xc51d)>99) return null
                    val friends=listOf(0x6402,0x6406,0x640a).count { long(it)!=0L }
                    return stats("Отряд","Жизни" to b(0xc51d),"Друзья" to friends,"Очки" to long(0xc52e))
                }
                "world_of_illusion" -> {
                    val mode=w(0xffd0)
                    val stage=w(0xffda)
                    if((mode!=3 && mode!=0x800c) || b(0xffd8) and 2!=0 || stage !in 1..5 ||
                        w(0xfd52)>99 || b(0xa038)>99) return null
                    return stats("Уровень $stage","Жизни" to w(0xfd52),"Карты" to b(0xa038))
                }
                "tmnt" -> {
                    // GX snapshots show HP 0x50 -> 0x4c after damage, not packed BCD.
                    val hp=b(0xc059)
                    val lives=b(0xc039)
                    if(hp !in 1..80 || lives>99) return null
                    return stats("Черепашки  ·  1P","Здоровье" to "$hp/80","Запас жизней" to lives)
                }
            }
            return null
        }

        fun axe(stage: String, lives: Int, hp: Int, magic: Int, continues: Int): MdStats? {
            if(lives !in 0..99 || hp>128 || magic>99 || continues>99) return null
            return stats("Этап $stage  ·  1P","Здоровье" to hp,"Жизни" to lives,"Магия" to magic,"Продолжения" to continues)
        }

        fun sonic(game: Int, lockOn: Boolean = false): MdStats? {
            val zone=b(0xfe10)
            val act=b(0xfe11)
            val sec=b(0xfe24)
            if(b(0xf600)!=12 || sec>=60 || b(0xfe23)>9 || w(0xfe20)>999 || b(0xfe12)>99) return null
            val scene=when(game) {
                1 -> {
                    if(b(0xd000)!=1 || b(0xd040)!=0x21) return null
                    when {
                        zone==1 && act==3 -> "Scrap Brain 3"
                        zone==5 && act==2 -> "Final Zone"
                        zone<zones1.size && act<3 -> "${zones1[zone]} ${act+1}"
                        else -> return null
                    }
                }
                2 -> {
                    // Knuckles in Sonic 2 retains bit 15 in solo play.
                    val solo=if(lockOn) 0x8000 else 0
                    if(w(0xffd8)!=solo || b(0xb000)==0 || w(0xb008)>=16384 || act>2) return null
                    val name=zones2[zone] ?: return null
                    "$name ${if(zone==5) 3 else act+1}"
                }
                else -> {
                    if(w(0x8000)==0 || w(0x8004)==0 || act>1 || w(0xb002)==0) return null
                    when {
                        zone==22 -> if(act==1) "Hidden Palace" else "Lava Reef 2"
                        zone==10 -> zones3[10]
                        zone<zones3.size -> "${zones3[zone]} ${minOf(act,b(0xee4f))+1}"
                        else -> return null
                    }
                }
            }
            val hero=if(game==1) 0xd000 else 0xb000
            val pos=hero + if(game==3) 16 else 8
            val time="${b(0xfe23)}:${sec.toString().padStart(2,'0')}"
            val values=mutableListOf("Кольца" to w(0xfe20).toString(),"Жизни" to b(0xfe12).toString(),"Время" to time)
            val air=when {
                game==1 && b(hero+0x22) and 64!=0 -> w(0xfe14)
                game==2 && b(hero+0x22) and 64!=0 && b(hero+0x24)<6 && b(hero+0x1c)!=0x17 -> b(hero+0x28)
                else -> -1
            }
            if(air in 0..30) values.add("Воздух" to "$air с")
            else values.add("Очки" to (long(0xfe26)*10L).toString())
            return MdStats(scene,values,terrain(game,w(pos)/16,w(pos+4)/16))
        }

        // 65 x 25 collision cells around the player. A foreground block is
        // 16 px. The layout and the chunk format differ between cartridges.
        fun terrain(game: Int, x: Int, y: Int): List<String>? {
            val rows=List(25) { dy ->
                var by=y+dy-12
                if(game==3 && w(0xee18) and 0x8000!=0) {
                    val period=(w(0xeeaa)+1)/16
                    if(period>0) by=Math.floorMod(by,period)
                }
                buildString(65) {
                    for(bx in x-32..x+32) append(if(solid(game,bx,by)) '#' else '.')
                }
            }
            return rows.takeIf { it.any { line -> '#' in line } }
        }

        fun solid(game: Int, x: Int, y: Int): Boolean {
            if(x<0 || y<0) return false
            if(game==1) {
                if(x>=1024 || y>=128) return false
                val chunk=b(0xa400+(y/16)*128+x/16)
                if(chunk==0) return false
                val at=((chunk-1) and 127)*512+(y%16)*32+(x%16)*2
                return w(at) and 0x2000 != 0
            }
            val col=x/8
            val row=y/8
            val index=if(game==2) {
                if(col>=128 || row>=16) return false
                0x8000+row*256+col
            } else {
                if(row>=32 || row>=w(0x8004) || col>=w(0x8000)) return false
                (w(0x8008+row*4)+col) and 65535
            }
            val at=b(index)*128+(y%8)*16+(x%8)*2
            return w(at) and 0xf000 != 0
        }
    }

    private val zones1=listOf("Green Hill","Labyrinth","Marble","Star Light","Spring Yard","Scrap Brain")
    private val zones2=mapOf(0 to "Emerald Hill",4 to "Metropolis",5 to "Metropolis",6 to "Wing Fortress",
        7 to "Hill Top",10 to "Oil Ocean",11 to "Mystic Cave",12 to "Casino Night",13 to "Chemical Plant",
        14 to "Death Egg",15 to "Aquatic Ruin",16 to "Sky Chase")
    private val zones3=listOf("Angel Island","Hydrocity","Marble Garden","Carnival Night","Flying Battery",
        "IceCap","Launch Base","Mushroom Hill","Sandopolis","Lava Reef","Sky Sanctuary","Death Egg")
    private val axeStages=listOf("1","2A","2B","3A","3B","4A","4B","5A","5B","6B","6A","7","8")
    private val heroes=listOf("Ray","Sheena","Brad Fang","Browny")
    private val places=listOf("","Duckburg","Mexico","Transylvania","Viking Ship","South Pole","Maharajah","Egypt","Hideout","Island")
    private val markets=mapOf(0x9052 to "Крыши",0x90d2 to "Рынок Аграбы",0x9172 to "Пустыня",
        0x91f2 to "Темница султана",0x9272 to "Пещера чудес",0x9332 to "Побег",0x93b2 to "Полёт на ковре",
        0x9432 to "Внутри лампы",0x94b2 to "Дворец султана",0x9552 to "Дворец Джафара",0x9632 to "Комната Яго")
}
