package com.denartes.bygdoketernal

import android.graphics.Bitmap
import android.graphics.BlurMaskFilter
import android.graphics.Canvas as AndroidCanvas
import android.graphics.Paint as AndroidPaint
import android.graphics.Rect
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawWithCache
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asAndroidBitmap
import androidx.compose.ui.graphics.drawscope.drawIntoCanvas
import androidx.compose.ui.graphics.nativeCanvas
import androidx.compose.ui.unit.dp
import kotlin.math.roundToInt

private data class ShadowLayer(
    val mask: Bitmap,
    val left: Float,
    val top: Float,
    val paint: AndroidPaint
)

internal fun Modifier.artworkShadow(image: ImageBitmap): Modifier = drawWithCache {
    val width = size.width.roundToInt()
    val height = size.height.roundToInt()
    if (width <= 0 || height <= 0) {
        onDrawWithContent { drawContent() }
    } else {
        val source = image.asAndroidBitmap()
        val scaled = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888)
        AndroidCanvas(scaled).drawBitmap(
            source,
            null,
            Rect(0, 0, width, height),
            AndroidPaint(AndroidPaint.FILTER_BITMAP_FLAG)
        )

        fun layer(radius: Float, x: Float, y: Float, color: Int): ShadowLayer {
            val offsets = IntArray(2)
            val blur = AndroidPaint().apply {
                maskFilter = BlurMaskFilter(radius, BlurMaskFilter.Blur.NORMAL)
            }
            val mask = scaled.extractAlpha(blur, offsets)
            return ShadowLayer(
                mask = mask,
                left = offsets[0] + x,
                top = offsets[1] + y,
                paint = AndroidPaint(AndroidPaint.FILTER_BITMAP_FLAG).apply { this.color = color }
            )
        }

        val layers = listOf(
            layer(5.5.dp.toPx(), 0.dp.toPx(), 2.5.dp.toPx(), 0xA7471908.toInt()),
            layer(3.dp.toPx(), (-0.5).dp.toPx(), 2.dp.toPx(), 0xB53A1505.toInt()),
            layer(2.dp.toPx(), 0.6.dp.toPx(), 3.dp.toPx(), 0xC02A0D03.toInt()),
            layer(0.8.dp.toPx(), 0.dp.toPx(), 0.5.dp.toPx(), 0xC52D0D02.toInt())
        )
        scaled.recycle()
        onDrawWithContent {
            drawIntoCanvas { canvas ->
                layers.forEach { layer ->
                    canvas.nativeCanvas.drawBitmap(layer.mask, layer.left, layer.top, layer.paint)
                }
            }
            drawContent()
        }
    }
}
