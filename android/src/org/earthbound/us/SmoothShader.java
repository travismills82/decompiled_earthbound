package org.earthbound.us;

import android.annotation.TargetApi;
import android.graphics.Bitmap;
import android.graphics.BitmapShader;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.RuntimeShader;
import android.graphics.Shader;

/** API 33+ only. Coordinates are in source texels, including the 48px gutters.
 * The same Scale4x kernel is compiled into both the Linux and Android builds. */
@TargetApi(33)
final class SmoothShader {
    private final Paint paint=new Paint();
    private final RuntimeShader shader=new RuntimeShader(
        "uniform shader frameBuffer; uniform float2 origin,ratio;"+
        "float4 readPixel(float2 p){return float4(frameBuffer.eval(p));}"+
        NativeGame.smoothShader().replace("vec4","float4").replace("vec2","float2")+
        "half4 main(float2 p){return half4(scale4x((p-origin)*ratio));}");
    private Bitmap source;
    private BitmapShader input;

    void draw(Canvas canvas,Bitmap frame,RectF area,boolean wide) {
        if (source!=frame) {
            source=frame;
            input=new BitmapShader(frame,Shader.TileMode.CLAMP,Shader.TileMode.CLAMP);
            input.setFilterMode(BitmapShader.FILTER_MODE_NEAREST);
        }
        float rx=(wide?352f:256f)/area.width();
        shader.setFloatUniform("origin",area.left-(wide?0:48f/rx),area.top);
        shader.setFloatUniform("ratio",rx,224f/area.height());
        shader.setInputBuffer("frameBuffer",input);
        paint.setShader(shader);
        canvas.drawRect(area,paint);
    }
}
