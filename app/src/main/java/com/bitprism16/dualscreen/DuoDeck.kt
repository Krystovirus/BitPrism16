package com.bitprism16.dualscreen

import androidx.compose.foundation.*
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import com.bitprism16.ui.overlay.DuoSettings
import com.bitprism16.ui.overlay.OverlayState

@Composable
internal fun DeckKey(label:String, selected:Boolean, modifier:Modifier=Modifier, action:()->Unit) {
    Box(modifier.heightIn(min=42.dp).background(if(selected) Color(0xFF74EDDA) else Color(0xFF1B293F),
        RoundedCornerShape(8.dp)).clickable(onClick=action).padding(6.dp),contentAlignment=Alignment.Center) {
        Text(label, color=if(selected) Color(0xFF062C2A) else Color(0xFFE5F0FF),fontWeight=FontWeight.Bold,fontSize=12.sp)
    }
}

@Composable
fun DuoDeck(state:OverlayState, style:(String)->Unit, wide:(String)->Unit, setting:(String,String)->Unit,
            save:(Int)->Unit, load:(Int)->Unit, mdProfile:MdProfile?=null) {
    val slot = remember(mdProfile) { mutableIntStateOf(1) }
    if(state.duoSystem=="MD" && mdProfile!=null) {
        MdPanel(mdProfile) { CommandDeck(state,style,wide,setting,save,load,slot) }
    } else CommandDeck(state,style,wide,setting,save,load,slot)
}

@Composable
private fun CommandDeck(state:OverlayState, style:(String)->Unit, wide:(String)->Unit, setting:(String,String)->Unit,
                        save:(Int)->Unit, load:(Int)->Unit, selectedSlot:MutableIntState) {
    var slot by selectedSlot
    val sega=state.duoSystem in com.bitprism16.scanner.DuoCartridge.sega
    var open by remember { mutableStateOf(false) }
    Row(Modifier.fillMaxSize().background(Color(0xFF080F1A))) {
        if(!sega) Box(Modifier.weight(1f).fillMaxHeight()) {
            AndroidView(factory={DuoFrameView(it)},modifier=Modifier.fillMaxSize())
            if(!open) DeckKey("Deck",false,Modifier.align(Alignment.TopEnd).padding(5.dp)) { open=true }
        }
        if(open || sega) Column(Modifier.weight(1.15f).fillMaxHeight().verticalScroll(rememberScrollState()).padding(8.dp),
            verticalArrangement=Arrangement.spacedBy(7.dp)) {
            Row(verticalAlignment=Alignment.CenterVertically) {
                Text("Prism Command Deck",Modifier.weight(1f),fontSize=15.sp,color=Color.White,fontWeight=FontWeight.Bold)
                if(!sega) DeckKey("Скрыть",false) { open=false }
            }
            listOf("classic" to "Classic","modern" to "Modern","modern_hd" to "Modern HD","uhd_3d" to "UHD 3D").chunked(2).forEach { pair ->
                Row(horizontalArrangement=Arrangement.spacedBy(4.dp)) {
                    pair.forEach { (id,title) -> DeckKey(title,state.graphicsStyle==id,Modifier.weight(1f)){style(id)} }
                }
            }
            if(state.duoSystem!="SMS") Row(horizontalArrangement=Arrangement.spacedBy(4.dp)) {
                listOf("auto" to "Авто","4_3" to "Исходный","extended" to (if(sega) "Wide" else "16:9")).forEach { (id,title) ->
                    DeckKey(title,state.widescreenMode==id,Modifier.weight(1f)){wide(id)}
                }
            }
            Row(horizontalArrangement=Arrangement.spacedBy(4.dp)) {
                (1..3).forEach { i -> DeckKey("Слот $i",slot==i,Modifier.weight(1f)){slot=i} }
            }
            Row(horizontalArrangement=Arrangement.spacedBy(4.dp)) {
                DeckKey("Записать",false,Modifier.weight(1f)){save(slot)}
                DeckKey("Загрузить",false,Modifier.weight(1f)){load(slot)}
            }
            if(state.statusMessage.isNotEmpty()) Text(state.statusMessage,color=Color(0xFF91F1DA),fontSize=12.sp)
            DuoSettings(state,setting)
        }
    }
}
