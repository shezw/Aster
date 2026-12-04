# Aster | A S T E R
# Single-CPU experiment summary | 2026-11-15
# @link: https://shezw.com
# @author: shezw
# @email: hello@shezw.com
import argparse
import csv
import json
import pathlib
import statistics
from single_frame import check
from single_frame_report import table


def main():
    p=argparse.ArgumentParser();p.add_argument('directory',type=pathlib.Path);args=p.parse_args()
    root=args.directory.resolve(); rows=[]; records=0
    summaries={mode:json.loads((root/mode/'summary.json').read_text()) for mode in ['scalar','autovector']}
    assert summaries['scalar']['metadata']['scenes']==summaries['autovector']['metadata']['scenes']
    for mode,s in summaries.items():
        assert s['metadata']['require_single_cpu'] and not s['metadata']['platform_hash_differences']
        for c in s['cases']:
            row={'mode':mode,'scene':c['scene']}
            for engine in ['thorvg','cairo']:
                item=c[engine];row[engine+'_draw_mean_ms']=item['fresh']['cold_render_ns']['mean_ms']
                row[engine+'_draw_100_total_ms']=item['fresh']['cold_render_ns']['sum_ms']
                row[engine+'_draw_median_ms']=item['fresh']['cold_render_ns']['median_ms']
                row[engine+'_peak_bytes']=item['memory']['peak_bytes']
                fresh=[]
                for sample_mode in ['fresh','retained']:
                    for variant in ['native','profiled']:
                        file=root/mode/'raw'/f"{c['scene']}-{sample_mode}-{engine}-{variant}.jsonl"
                        for line in file.read_text().splitlines():
                            sample=json.loads(line)['sample'];check(sample,sample_mode,1 if sample_mode=='fresh' else 100)
                            x=sample['execution'];assert x['required_single_cpu']
                            assert x['auto_vectorization_disabled']==(mode=='scalar')
                            assert x['cpu_before']==x['cpu_after']==x['affinity_cpu_before']==x['affinity_cpu_after']==0
                            records+=1
                            if sample_mode=='fresh' and variant=='native':fresh.append(sample)
                assert len(fresh)==100
                row[engine+'_thread_cpu_mean_ms']=statistics.mean(s['execution']['cold_thread_cpu_ns'] for s in fresh)/1e6
                row[engine+'_process_cpu_mean_ms']=statistics.mean(s['execution']['cold_process_cpu_ns'] for s in fresh)/1e6
                row[engine+'_thread_to_process_cpu_ratio']=sum(s['execution']['cold_thread_cpu_ns'] for s in fresh)/sum(s['execution']['cold_process_cpu_ns'] for s in fresh)
                partner=next(v for v in summaries['autovector']['cases'] if v['scene']==c['scene'])
                assert item['first_hash']==partner[engine]['first_hash']
                assert item['memory']==partner[engine]['memory'],(c['scene'],engine,'memory changed')
            row['cairo_to_thorvg_ratio']=row['cairo_draw_mean_ms']/row['thorvg_draw_mean_ms']
            row['cairo_to_thorvg_thread_cpu_ratio']=row['cairo_thread_cpu_mean_ms']/row['thorvg_thread_cpu_mean_ms']
            rows.append(row)
    assert records==9888
    paired=json.loads((root/'paired/summary.json').read_text())
    grouped={}
    for line in (root/'paired/raw.jsonl').read_text().splitlines():
        entry=json.loads(line);sample=entry['sample'];check(sample,'fresh',1)
        x=sample['execution'];assert x['required_single_cpu'] and x['cpu_before']==x['cpu_after']==0
        assert x['auto_vectorization_disabled']==(entry['autovector']=='off')
        grouped.setdefault((entry['scene'],entry['autovector'],entry['engine']),[]).append(entry)
    assert len(grouped)==12 and all(len(v)==100 for v in grouped.values())
    for row in paired['rows']:
        entries=grouped[row['scene'],row['autovector'],row['engine']]
        assert [e['repeat'] for e in entries]==list(range(100))
        assert statistics.mean(e['sample']['cold_render_ns'] for e in entries)/1e6==row['mean_ms']
        mode='scalar' if row['autovector']=='off' else 'autovector'
        ref=next(c for c in summaries[mode]['cases'] if c['scene']==row['scene'])[row['engine']]['first_hash']
        assert all(e['sample']['first_hash']==ref for e in entries)
    doc={'schema':1,'verified_processes':records,'paired_processes':1200,'paired':paired,
         'same_pixels_all_modes_and_original_mac':True,
         'all_processes_one_thread_cpu_zero':True,'rows':rows}
    (root/'comparison.json').write_text(json.dumps(doc,indent=2)+'\n')
    with (root/'comparison.csv').open('w',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=list(rows[0]),lineterminator='\n');writer.writeheader();writer.writerows(rows)
    header='<!-- Aster | A S T E R | 2026-11-15 | @link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->\n'
    sections=['# 同一 Linux CPU 0：自动向量化开/关\n\n每行均为 100 次独立单帧的平均值；T=ThorVG，C=Cairo/Pixman。单位 ms。\n']
    combined=[]
    for a in rows[:12]:
        b=next(r for r in rows[12:] if r['scene']==a['scene'])
        combined.append([a['scene']]+[f"{r[k]:.3f}" for r in [a,b] for k in ['thorvg_draw_mean_ms','cairo_draw_mean_ms','cairo_to_thorvg_ratio']])
    sections.append(table(['场景','关闭 T','关闭 C','关闭 C/T','开启 T','开启 C','开启 C/T'],combined))
    paired_rows=[]
    for scene in ['rects','curves_static','blur']:
        values=[]
        for mode in ['off','on']:
            t=next(r for r in paired['rows'] if (r['scene'],r['autovector'],r['engine'])==(scene,mode,'thorvg'))['mean_ms']
            c=next(r for r in paired['rows'] if (r['scene'],r['autovector'],r['engine'])==(scene,mode,'cairo'))['mean_ms']
            values.extend([t,c,c/t])
        paired_rows.append([scene]+[f'{v:.3f}' for v in values])
    sections.append('\n## 追加交错复核：每格100次\n\n初批矩形有较大耗时高值，模糊出现显著向量化差异，因此对这两项和曲线追加交错运行。下表不删减原始样本。\n\n'+
        table(['场景','关闭 T','关闭 C','关闭 C/T','开启 T','开启 C','开启 C/T'],paired_rows))
    sections.append('\n## 关闭自动向量化：壁钟与线程 CPU 时间\n\n'+table(
        ['场景','T 壁钟','T 线程 CPU','C 壁钟','C 线程 CPU','线程 CPU C/T'],
        [[r['scene']]+[f"{r[k]:.3f}" for k in ['thorvg_draw_mean_ms','thorvg_thread_cpu_mean_ms','cairo_draw_mean_ms','cairo_thread_cpu_mean_ms','cairo_to_thorvg_thread_cpu_ratio']]
         for r in rows if r['mode']=='scalar']))
    sections.append('\n`empty` 是计时底噪，不解读其倍率。线程 CPU 时间排除等待调度的时间；计时器包围范围比 wall timer 略宽，短场景可出现微小差值。'
        '两种配置的首末帧、100 次内存数据完全一致，也与历史 macOS 初始图一致。'
        '这里的关闭仅指库显式 SIMD 和编译器 loop/SLP 自动向量化；系统 libc/libm 及编译器内存搬运仍可能使用 CPU 向量指令。\n')
    (root/'TABLES.md').write_text(header+'\n'.join(sections))
    print('PASS: 9888 primary + 1200 interleaved processes, CPU 0, one thread, no SDL, correct vector flags, identical pixels')
    print(sections[1])


if __name__=='__main__':main()
