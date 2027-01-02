// SPDX-License-Identifier: GPL-3.0-only
package com.bitprism16.dualscreen

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.bitprism16.bridge.NativeEngine
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.isActive
import kotlinx.coroutines.withContext

private val sea = Color(0xFF74EDDA)
private val ink = Color(0xFF080F1A)
private val muted = Color(0xFFA8BCD5)
private val amber = Color(0xFFFFCC73)
private val keys = mapOf("A" to "Y","B" to "B","C" to "A","X" to "L1",
    "Y" to "X","Z" to "R1","Start" to "Start","Mode" to "Select")

@Composable
internal fun MdPanel(profile: MdProfile, command: @Composable () -> Unit) {
    var page by remember(profile) { mutableIntStateOf(if(profile.reader==null) 1 else 0) }
    Column(Modifier.fillMaxSize().background(ink)) {
        Row(Modifier.fillMaxWidth().padding(6.dp),horizontalArrangement=Arrangement.spacedBy(5.dp)) {
            if(profile.reader!=null) DeckKey("Игра",page==0,Modifier.weight(1f)){ page=0 }
            if(profile.buttons.isNotEmpty()) DeckKey("Кнопки",page==1,Modifier.weight(1f)){ page=1 }
            DeckKey("Deck",page==2,Modifier.weight(1f)){ page=2 }
        }
        Box(Modifier.weight(1f).fillMaxWidth()) {
            if(page==2) command()
            else key(page) {
                Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(horizontal=10.dp,vertical=4.dp),
                    verticalArrangement=Arrangement.spacedBy(6.dp)) {
                    Text(profile.title,color=muted,fontSize=13.sp,maxLines=2,overflow=TextOverflow.Ellipsis)
                    if(page==0 && profile.reader!=null) MdLive(profile) else MdControls(profile)
                }
            }
        }
    }
}

@Composable
private fun MdLive(profile: MdProfile) {
    val reader=profile.reader ?: return
    // Scoped to the visible presentation and the game tab. One atomic read per
    // tick, decoded off the UI thread. Clear old values as soon as play ends.
    val frame by produceState<MdStats?>(null,reader) {
        while(isActive) {
            value=withContext(Dispatchers.Default) {
                MdTelemetry.decode(reader,NativeEngine.readMemory(NativeEngine.DOMAIN_WRAM,0,MdTelemetry.SIZE))
            }
            delay(100)
        }
    }
    val stats=frame
    if(stats==null) {
        Text("Ждём начала уровня",color=sea,fontSize=17.sp,fontWeight=FontWeight.Bold)
        if(profile.buttons.isNotEmpty()) MdControls(profile)
        return
    }
    Text(stats.scene,color=Color.White,fontWeight=FontWeight.Bold,fontSize=19.sp)
    BoxWithConstraints(Modifier.fillMaxWidth()) {
        val cols=if(maxWidth>=380.dp || stats.values.size<=3) stats.values.size else 2
        Column(verticalArrangement=Arrangement.spacedBy(4.dp)) {
            stats.values.chunked(cols).forEach { group ->
                Row(Modifier.fillMaxWidth(),horizontalArrangement=Arrangement.spacedBy(5.dp)) {
                    group.forEach { (label,v) ->
                        Column(Modifier.weight(1f).background(Color(0xFF16263A),RoundedCornerShape(8.dp)).padding(8.dp)) {
                            Text(label,color=muted,fontSize=12.sp)
                            Text(v,color=if(label=="Воздух") amber else sea,fontSize=19.sp,fontWeight=FontWeight.Bold)
                        }
                    }
                }
            }
        }
    }
    stats.terrain?.let { rows ->
        Canvas(Modifier.fillMaxWidth().heightIn(max=208.dp).aspectRatio(65f/25f).background(Color(0xFF101D30))) {
            val scale=minOf(size.width/65f,size.height/25f)
            val left=(size.width-scale*65)/2
            val top=(size.height-scale*25)/2
            rows.forEachIndexed { y,row ->
                row.forEachIndexed { x,v ->
                    if(v=='#') drawRect(if(y>0 && rows[y-1][x]=='#') Color(0xFF296279) else sea,
                        Offset(left+x*scale,top+y*scale),Size(scale+0.5f,scale+0.5f))
                }
            }
            drawCircle(ink,scale*1.35f,center)
            drawCircle(amber,scale*0.88f,center)
        }
        Text("●  Игрок     ▰  Рельеф     ·     16 пикселей на клетку",fontSize=12.sp,color=amber)
    }
}

@Composable
private fun MdControls(profile: MdProfile) {
    Text("Геймпад  →  Mega Drive    ·    стандартная раскладка",color=muted,fontSize=12.sp)
    profile.buttons.forEach { (button,action) ->
        Row(Modifier.fillMaxWidth().background(Color(0xFF152336),RoundedCornerShape(8.dp)).padding(9.dp),
            verticalAlignment=Alignment.CenterVertically) {
            Text("${keys[button]}  →  $button",Modifier.width(106.dp),color=sea,fontWeight=FontWeight.Bold,fontSize=14.sp)
            Text(action,Modifier.weight(1f),fontSize=14.sp,color=Color.White)
        }
    }
}
