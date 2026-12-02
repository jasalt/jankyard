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
    uniform float age,time; varying lowp vec3 color;
    void main() {
      vec3 p=vec3(point,1.0)*camera; // row-major model, column-major uniform
      float gain=1.224*pow(.955,age);
      color=1.0-exp(-gain*(.55+.45*cos(age*.13+time*.12+vec3(0.,2.1,4.2))));
      // z <= w clips the segment against the same w >= 1e-5 near plane as Canvas.
      gl_Position=vec4(scale*p.xy,2e-5-p.z,p.z);
    }`));
  gl.attachShader(program,shader(gl.FRAGMENT_SHADER,`precision mediump float;
    varying lowp vec3 color; void main() { gl_FragColor=vec4(color,1.0); }`));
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
  const scale=uniform('scale'), camera=uniform('camera'), age=uniform('age'), time=uniform('time');
  gl.clearColor(2/255,3/255,6/255,1); gl.enable(gl.BLEND); gl.blendFunc(gl.ONE,gl.ONE);
  const matrix=new Float32Array(9);
  return function draw(w,h,history,origin,count,seconds) {
    const s=Math.min(w/3.2,h/2);
    gl.viewport(0,0,w,h); gl.clear(gl.COLOR_BUFFER_BIT); gl.uniform2f(scale,2*s/w,2*s/h);
    gl.uniform1f(time,seconds);
    for(let n=0;n<count;n++) {
      const base=9*((origin+n)%78);
      matrix.set(history.subarray(base,base+9));
      gl.uniformMatrix3fv(camera,false,matrix); gl.uniform1f(age,n);
      gl.drawArrays(gl.LINES,0,vertices.length/2);
    }
  };
}
