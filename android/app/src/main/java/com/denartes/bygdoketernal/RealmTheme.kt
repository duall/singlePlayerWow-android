package com.denartes.bygdoketernal

import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.material3.Typography
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawWithCache
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.graphics.BlendMode
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Paint
import androidx.compose.ui.graphics.Shadow
import androidx.compose.ui.graphics.TileMode
import androidx.compose.ui.graphics.drawscope.drawIntoCanvas
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.Font
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

val RealmAsulFontFamily = FontFamily(
    Font(R.font.asul_regular, weight = FontWeight.Normal),
    Font(R.font.asul_bold, weight = FontWeight.Bold)
)

val RealmTypography = Typography(
    headlineSmall = TextStyle(fontFamily = RealmAsulFontFamily, fontWeight = FontWeight.Bold),
    titleLarge = TextStyle(fontFamily = RealmAsulFontFamily, fontWeight = FontWeight.Bold),
    titleMedium = TextStyle(fontFamily = RealmAsulFontFamily, fontWeight = FontWeight.Bold),
    titleSmall = TextStyle(fontFamily = RealmAsulFontFamily, fontWeight = FontWeight.Bold),
    bodyLarge = TextStyle(fontFamily = RealmAsulFontFamily),
    bodyMedium = TextStyle(fontFamily = RealmAsulFontFamily),
    bodySmall = TextStyle(fontFamily = RealmAsulFontFamily),
    labelLarge = TextStyle(fontFamily = RealmAsulFontFamily, fontWeight = FontWeight.Bold),
    labelMedium = TextStyle(fontFamily = RealmAsulFontFamily, fontWeight = FontWeight.Bold),
    labelSmall = TextStyle(fontFamily = RealmAsulFontFamily)
)

val RealmGoldGradient: Brush = Brush.verticalGradient(
    colorStops = arrayOf(
        0.0f to Color(0xFFF7E286),
        0.31f to Color(0xFFF6D765),
        0.81f to Color(0xFFBD711F)
    ),
    tileMode = TileMode.Clamp
)

@Composable
fun RealmGoldText(
    text: String,
    modifier: Modifier = Modifier,
    fontSize: androidx.compose.ui.unit.TextUnit = 47.sp,
    textAlign: TextAlign? = null,
) {
    val fontSizePx = with(androidx.compose.ui.platform.LocalDensity.current) { fontSize.toPx() }
    val scale = fontSizePx / 47f
    val goldText = AnnotatedString(
        text = text,
        spanStyle = SpanStyle(brush = RealmGoldGradient)
    )
    Box(modifier = modifier) {
        Text(
            text = text,
            modifier = Modifier.matchParentSize().burnShadow(scale).clearAndSetSemantics {},
            color = Color(0xFF54240B),
            fontFamily = RealmAsulFontFamily,
            fontWeight = FontWeight.Bold,
            fontSize = fontSize,
            textAlign = textAlign,
            style = TextStyle(
                shadow = Shadow(
                    color = Color(0xFF54240B),
                    offset = Offset(0f, 2f * scale),
                    blurRadius = 2.5f * scale
                )
            )
        )
        Text(
            text = goldText,
            modifier = Modifier.goldBevel(scale),
            fontFamily = RealmAsulFontFamily,
            fontWeight = FontWeight.Bold,
            fontSize = fontSize,
            textAlign = textAlign
        )
    }
}

private fun Modifier.burnShadow(scale: Float): Modifier = drawWithCache {
    val padding = 8f * scale
    val bounds = Rect(-padding, -padding, size.width + padding, size.height + padding)
    val burn = Paint().apply { blendMode = BlendMode.ColorBurn }
    onDrawWithContent {
        drawIntoCanvas { canvas ->
            repeat(2) {
                canvas.saveLayer(bounds, burn)
                drawContent()
                canvas.restore()
            }
        }
    }
}

private fun Modifier.goldBevel(scale: Float): Modifier = drawWithCache {
    val edge = 1.2f * scale
    val bounds = Rect(-4f * scale, -4f * scale, size.width + 4f * scale, size.height + 4f * scale)
    val removeShiftedGlyph = Paint().apply { blendMode = BlendMode.DstOut }
    val highlight = Paint().apply { blendMode = BlendMode.Hardlight }
    val shade = Paint().apply { blendMode = BlendMode.Multiply }

    onDrawWithContent {
        drawContent()

        fun drawEdge(dx: Float, dy: Float, color: Color, composite: Paint) {
            drawIntoCanvas { canvas ->
                canvas.saveLayer(bounds, composite)
                drawContent()
                canvas.saveLayer(bounds, removeShiftedGlyph)
                canvas.translate(dx, dy)
                drawContent()
                canvas.restore()
                drawRect(color, blendMode = BlendMode.SrcIn)
                canvas.restore()
            }
        }

        drawEdge(edge, edge, Color(0xFFF0E8C9).copy(alpha = 0.46f), highlight)
        drawEdge(-edge, -edge, Color(0xFF66300C).copy(alpha = 0.62f), shade)
    }
}

fun Modifier.realmContentContainer(
    borderWidth: Dp = 2.dp,
    cornerRadius: Dp = 8.dp,
): Modifier = this
    .clip(RoundedCornerShape(cornerRadius))
    .border(borderWidth, Color(0xFFD0A84B), RoundedCornerShape(cornerRadius))
    .padding(12.dp)
