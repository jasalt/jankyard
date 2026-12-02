// The build-time Slug asset: the same picture-plane quad and band/curve
// textures the desktop GL window uploads, plus the picture-plane fragment
// hook. The browser draws real Slug geometry instead of sampling contours.
function makeSlugRenderer(gl, asset, hook) {
  function shader(type, source) {
    const sh=gl.createShader(type);
    gl.shaderSource(sh,source); gl.compileShader(sh);
    if (!gl.getShaderParameter(sh,gl.COMPILE_STATUS)) throw Error(gl.getShaderInfoLog(sh));
    return sh;
  }
  const vertexSource=`#version 300 es
    precision highp float;
    in vec3 a_position;
    in vec4 a_color;
    in vec4 a_emCoord;
    in vec4 a_bandTransform;
    in vec4 a_shapeData;
    in float a_effectId;
    uniform mat4 u_mvp;
    out vec2 v_emCoord;
    out vec4 v_color;
    flat out vec4 v_bandTransform;
    flat out vec4 v_shapeData;
    void main() {
      v_emCoord = a_emCoord.xy;
      v_color = a_color;
      v_bandTransform = a_bandTransform;
      v_shapeData = a_shapeData;
      gl_Position = u_mvp * vec4(a_position, 1.0);
    }`;
  const fragmentSource=hook + `
void main() {
  vec2 pixelWidth = vec2(fwidth(v_emCoord.x), fwidth(v_emCoord.y));
  float fill = slug_Render(v_emCoord, 1.0 / pixelWidth, v_bandTransform,
                           ivec2(v_shapeData.xy), ivec2(v_shapeData.zw));
  fragColor = slipstream_fragment(v_color, fill, -1.0, v_emCoord, 1.0);
}`;
  const program=gl.createProgram();
  gl.attachShader(program,shader(gl.VERTEX_SHADER,vertexSource));
  gl.attachShader(program,shader(gl.FRAGMENT_SHADER,fragmentSource));
  gl.linkProgram(program);
  if (!gl.getProgramParameter(program,gl.LINK_STATUS)) throw Error(gl.getProgramInfoLog(program));
  gl.useProgram(program);
  const uMvp=gl.getUniformLocation(program,'u_mvp'), uDecay=gl.getUniformLocation(program,'u_decay'), uTime=gl.getUniformLocation(program,'u_time');
  const uFrames=[];
  for(let i=0;i<78;i++) uFrames.push(gl.getUniformLocation(program,'u_frame'+i));
  const curve=asset.curve, band=asset.band;
  const texCurve=uploadTexture(gl,curve), texBand=uploadTexture(gl,band);
  gl.uniform1i(gl.getUniformLocation(program,'u_curveTexture'),0);
  gl.uniform1i(gl.getUniformLocation(program,'u_bandTexture'),1);
  gl.uniform1i(gl.getUniformLocation(program,'u_textureWidth'),band.width);
  const vertices=asset.vertices, indices=asset.indices;
  const vbo=gl.createBuffer(), ebo=gl.createBuffer();
  gl.bindBuffer(gl.ARRAY_BUFFER,vbo);
  gl.bufferData(gl.ARRAY_BUFFER,new Float32Array(vertices),gl.STATIC_DRAW);
  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER,ebo);
  gl.bufferData(gl.ELEMENT_ARRAY_BUFFER,new Uint16Array(indices),gl.STATIC_DRAW);
  const stride=20*4;
  const attrs=[['a_position',3,0],['a_color',4,12],['a_emCoord',4,28],['a_bandTransform',4,44],['a_shapeData',4,60],['a_effectId',1,76]];
  for(const [name,size,offset] of attrs) {
    const loc=gl.getAttribLocation(program,name);
    gl.enableVertexAttribArray(loc); gl.vertexAttribPointer(loc,size,gl.FLOAT,false,stride,offset);
  }
  gl.disable(gl.BLEND);
  const mvp=new Float32Array([0.625,0,0,0,0,1,0,0,0,0,-1,0,0,0,0,1]);
  const matrix=new Float32Array(9);
  return function draw(w,h,history,origin,count,seconds) {
    const s=Math.min(w/3.2,h/2);
    gl.viewport(0,0,w,h); gl.clearColor(0.006,0.012,0.024,1); gl.clear(gl.COLOR_BUFFER_BIT);
    gl.uniformMatrix4fv(uMvp,false,mvp);
    gl.uniform1f(uDecay,0.955);
    gl.uniform1f(uTime,seconds);
    for(let i=0;i<count;i++) {
      const base=9*((origin+i)%78);
      matrix.set(history.subarray(base,base+9));
      gl.uniformMatrix3fv(uFrames[i],false,matrix);
    }
    gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D,texCurve);
    gl.activeTexture(gl.TEXTURE1); gl.bindTexture(gl.TEXTURE_2D,texBand);
    gl.drawElements(gl.TRIANGLES,indices.length,gl.UNSIGNED_SHORT,0);
  };
}

function uploadTexture(gl,texture) {
  const tex=gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D,tex);
  gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.NEAREST);
  gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.NEAREST);
  gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE);
  gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_T,gl.CLAMP_TO_EDGE);
  const bytes=Uint8Array.from(atob(texture.base64),c=>c.charCodeAt(0));
  if(texture.format==='rgba32f') {
    gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA32F,texture.width,texture.height,0,gl.RGBA,gl.FLOAT,bytes.buffer);
  } else if(texture.format==='rgba16f') {
    gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA16F,texture.width,texture.height,0,gl.RGBA,gl.HALF_FLOAT,bytes.buffer);
  } else if(texture.format==='rg16ui') {
    gl.texImage2D(gl.TEXTURE_2D,0,gl.RG16UI,texture.width,texture.height,0,gl.RG_INTEGER,gl.UNSIGNED_SHORT,bytes.buffer);
  } else if(texture.format==='rgba16ui') {
    gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA16UI,texture.width,texture.height,0,gl.RGBA_INTEGER,gl.UNSIGNED_SHORT,bytes.buffer);
  } else throw Error('unsupported texture format '+texture.format);
  return tex;
}
