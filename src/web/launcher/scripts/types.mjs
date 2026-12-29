// The compiler accepts explicit any even under strict mode. Visit type nodes
// so comments, user-facing text and identifiers named "any" stay legal.
import ts from 'typescript';

export function checkTypes(path, source) {
  if (!/\.[cm]?tsx?$/.test(path)) return;
  const file = ts.createSourceFile(path, source, ts.ScriptTarget.Latest);
  function visit(node) {
    if (node.kind === ts.SyntaxKind.AnyKeyword) {
      const {line, character} = file.getLineAndCharacterOfPosition(node.getStart(file));
      throw Error(`${path}:${line + 1}:${character + 1} has an explicit any type. Narrow unknown input before using it.`);
    }
    ts.forEachChild(node, visit);
  }
  visit(file);
}
