// Things at a fixed place of the screen that show and hide.
import type { JSX } from "solid-js";
import { jump } from "@pocketjs/framework/animation";
import type { NodeMirror } from "@pocketjs/framework/solid";
import { View } from "@pocketjs/framework/solid/components";

const visible = new Set<NodeMirror>();

export function show(...nodes: readonly NodeMirror[]): void {
  for (const node of nodes) {
    if (visible.has(node)) continue;
    visible.add(node);
    jump(node, "opacity", 1);
  }
}

export function hide(...nodes: readonly NodeMirror[]): void {
  for (const node of nodes) if (visible.delete(node)) jump(node, "opacity", 0);
}

export function hideAll(): void {
  hide(...visible);
}

interface ItemProps {
  x: number; y: number; w?: number; h?: number;
  color?: string; radius?: number;
  /** Width of a black border. */
  line?: number; lineColor?: string;
  ref?: (node: NodeMirror) => void; children?: JSX.Element;
}

/** Hidden until `show`. */
export function Item(props: ItemProps) {
  return (
    <View
      class="absolute overflow-hidden"
      ref={props.ref}
      style={{
        insetL: props.x, insetT: props.y, opacity: 0,
        ...(props.w === undefined ? {} : { width: props.w }),
        ...(props.h === undefined ? {} : { height: props.h }),
        ...(props.color === undefined ? {} : { bgColor: props.color }),
        ...(props.radius === undefined ? {} : { radius: props.radius }),
        ...(props.line === undefined ? {} : { borderWidth: props.line, borderColor: props.lineColor ?? "#000000" }),
      }}
    >
      {props.children}
    </View>
  );
}

/** Keeps nodes in the order they are created. */
export const keep = (list: NodeMirror[]) => (node: NodeMirror) => { list.push(node); };
