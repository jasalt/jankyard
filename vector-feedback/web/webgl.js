// Upload the host-Jank contours once. Draw one line list per history matrix.
function makeGLRenderer(gl, contours) {
  function shader(type, source) {
    const sh=gl.createShader(type);
    gl.shaderSource(sh,source); gl.compileShader(sh);
    if (!gl.getShaderParameter(sh,gl.COMPILE_STATUS)) throw Error(gl.getShaderInfoLog(sh));
    return sh;
  }
  const program=gl.createProgram();
  gl.attachShader(program,shader(gl.VERTEX_SHADER,`attribute vec2 point;
    uniform mat3 camera; uniform vec2 scale;
    void main() {
      vec3 p=camera*vec3(point,1.0);
      // z <= w clips the segment against the same w >= 1e-5 near plane as Canvas.
      gl_Position=vec4(scale*p.xy,2e-5-p.z,p.z);
    }`));
  gl.attachShader(program,shader(gl.FRAGMENT_SHADER,`precision mediump float;
    uniform vec3 tint; void main() { gl_FragColor=vec4(tint,1.0); }`));
  gl.linkProgram(program);
  if (!gl.getProgramParameter(program,gl.LINK_STATUS)) throw Error(gl.getProgramInfoLog(program));
  gl.useProgram(program);
  const vertices=[];
  for(const path of contours) for(let i=1;i<path.length;i++) vertices.push(...path[i-1],...path[i]);
  gl.bindBuffer(gl.ARRAY_BUFFER,gl.createBuffer());
  gl.bufferData(gl.ARRAY_BUFFER,new Float32Array(vertices),gl.STATIC_DRAW);
  const point=gl.getAttribLocation(program,'point');
  gl.enableVertexAttribArray(point); gl.vertexAttribPointer(point,2,gl.FLOAT,false,0,0);
  const uniform=name=>gl.getUniformLocation(program,name);
  const scale=uniform('scale'), camera=uniform('camera'), tint=uniform('tint');
  gl.clearColor(2/255,3/255,6/255,1); gl.enable(gl.BLEND); gl.blendFunc(gl.ONE,gl.ONE);
  const matrix=new Float32Array(9);
  return {
    clear(w,h,s) {
      gl.viewport(0,0,w,h); gl.clear(gl.COLOR_BUFFER_BIT); gl.uniform2f(scale,2*s/w,2*s/h);
    },
    trail(history,base,r,g,b) {
      // WebGL uniforms are column-major; the model stores rows.
      for(let i=0;i<3;i++) for(let j=0;j<3;j++) matrix[3*i+j]=history[base+3*j+i];
      gl.uniformMatrix3fv(camera,false,matrix); gl.uniform3f(tint,r/255,g/255,b/255);
      gl.drawArrays(gl.LINES,0,vertices.length/2);
    }
  };
}
