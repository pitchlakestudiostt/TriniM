// Shared page header: small page-kind caption + large title + optional actions on the right.
// Keeps pages visually consistent in one place.
import * as React from 'react';
import { cn } from '@/lib/utils';

interface Props {
  eyebrow?: string;
  title: string;
  subtitle?: string;
  className?: string;
  children?: React.ReactNode;
}

export function SectionHead({ eyebrow, title, subtitle, className, children }: Props) {
  return (
    <div className={cn('flex items-start justify-between mb-6', className)}>
      <div>
        {eyebrow && <div className="caption pb-1.5">{eyebrow}</div>}
        <h1 className="text-[22px] font-semibold tracking-tight leading-tight">{title}</h1>
        {subtitle && <p className="text-[13px] text-muted-foreground mt-1 max-w-[520px]">{subtitle}</p>}
      </div>
      {children && <div className="flex items-center gap-2">{children}</div>}
    </div>
  );
}
