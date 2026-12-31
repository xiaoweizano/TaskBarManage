// check_l10n.js：界面翻译一致性自检（node tools/check_l10n.js，由 run_tests.bat 调用）
// ① src/l10n_en.inc 无重复键；
// ② 源码（src/*.cpp, src/*.h）里含非 ASCII 的宽字面量都必须在词表里（少量白名单除外）；
// ③ 词表里的每个键都在源码字面量中出现（无失效词条）。
// 说明：源码文件受 E-SafeNet 加密保护，只有白名单进程（node / 编译器）能读到明文，所以用脚本而非 exe。
'use strict';
const fs = require('fs');
const path = require('path');

const root = path.resolve(__dirname, '..');
const srcDir = path.join(root, 'src');

function readText(p) {
  return fs.readFileSync(p, 'utf8').replace(/^﻿/, '');
}

// 从 s[pos] 开始解一个 C 字面量（pos 指向开引号之后）。返回 [内容, 闭引号后的位置]
function decodeLiteral(s, pos) {
  let out = '';
  while (pos < s.length) {
    const c = s[pos++];
    if (c === '"') break;
    if (c === '\\' && pos < s.length) {
      const e = s[pos++];
      if (e === 'n') out += '\n';
      else if (e === 'r') out += '\r';
      else if (e === 't') out += '\t';
      else if (e === '\\') out += '\\';
      else if (e === '"') out += '"';
      else if (e === '0') out += '\0';
      else out += e;
    } else {
      out += c;
    }
  }
  return [out, pos];
}

function hasNonAscii(s) {
  for (let i = 0; i < s.length; i++) if (s.charCodeAt(i) > 127) return true;
  return false;
}

function skipCharLiteral(s, i) {         // i 指向开引号
  let p = i + 1;
  while (p < s.length) {
    if (s[p] === '\\') { p += 2; continue; }
    if (s[p] === "'") return p + 1;
    p++;
  }
  return p;
}

// 扫描 C++ 源码，收集含非 ASCII 的宽字面量（相邻字面量拼接成一个）
function scanLiterals(s, out) {
  const n = s.length;
  let i = 0;
  while (i < n) {
    const c = s[i];
    if (c === '/' && s[i + 1] === '/') { while (i < n && s[i] !== '\n') i++; continue; }
    if (c === '/' && s[i + 1] === '*') { const e = s.indexOf('*/', i + 2); i = e < 0 ? n : e + 2; continue; }
    if (c === "'") { i = skipCharLiteral(s, i); continue; }
    if (c === 'L' && s[i + 1] === "'") { i = skipCharLiteral(s, i + 1); continue; }
    if (c === '"') { const r = decodeLiteral(s, i + 1); i = r[1]; continue; }
    if (c === 'L' && s[i + 1] === '"') {
      let full = '';
      let p = i + 2;
      for (;;) {
        const r = decodeLiteral(s, p);
        full += r[0];
        p = r[1];
        let q = p;
        while (q < n && /\s/.test(s[q])) q++;
        if (s[q] === 'L' && s[q + 1] === '"') { p = q + 2; continue; }
        break;
      }
      i = p;
      if (hasNonAscii(full)) out.add(full);
      continue;
    }
    i++;
  }
}

// ① 读词表
const inc = readText(path.join(srcDir, 'l10n_en.inc'));
const keys = new Set();
let dup = 0;
for (let i = 0; i < inc.length;) {
  if (inc[i] === '{') {
    let j = i + 1;
    while (j < inc.length && /\s/.test(inc[j])) j++;
    if (inc[j] === 'L' && inc[j + 1] === '"') {
      const r = decodeLiteral(inc, j + 2);
      if (keys.has(r[0])) { console.log('DUP key: ' + r[0]); dup++; }
      keys.add(r[0]);
      i = r[1];
      continue;
    }
  }
  i++;
}

// ② 扫源码
const lits = new Set();
for (const f of fs.readdirSync(srcDir)) {
  if (!/\.(cpp|h)$/.test(f) || f === 'l10n.cpp') continue;
  scanLiterals(readText(path.join(srcDir, f)), lits);
}

// 白名单：有意不翻译的字面量
const allow = new Set();
allow.add('简体中文');                                     // 语言名用本族语显示
allow.add('规则文件 (*.ini)\0*.ini\0所有文件 (*.*)\0*.*\0'); // Win32 文件对话框过滤器（双 \0 分隔格式）

let missing = 0;
for (const l of lits) {
  if (keys.has(l) || allow.has(l)) continue;
  console.log('MISSING key: ' + JSON.stringify(l));
  missing++;
}

// ③ 失效词条
let unused = 0;
for (const k of keys) {
  if (!lits.has(k)) { console.log('UNUSED key: ' + JSON.stringify(k)); unused++; }
}

console.log(`keys=${keys.size} literals=${lits.size} dup=${dup} missing=${missing} unused=${unused}`);
const ok = dup === 0 && missing === 0 && unused === 0;
console.log(ok ? 'L10N CHECK PASS' : 'L10N CHECK FAIL');
process.exit(ok ? 0 : 1);
